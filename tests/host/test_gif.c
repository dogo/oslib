#include "oslib.h"
#include "test.h"
#include <assert.h>

const u8 osl_pixelWidth[6] = { 16, 16, 16, 32, 4, 8 };
const u8 osl_paletteSizes[6] = { 0, 0, 0, 0, 4, 8 };
int osl_colorKeyEnabled, osl_colorKeyValue;
static int liveImages, livePalettes, conversions, failConversion;
static u32 conversionPixel;

OSL_IMAGE *oslCreateImage(int width, int height, short location, short format) {
	if (width <= 0 || height <= 0 || format < 0 || format > OSL_PF_8BIT)
		return NULL;
	OSL_IMAGE *img = calloc(1, sizeof(*img));
	if (!img)
		return NULL;
	img->realSizeX = (width + 1) & ~1;
	img->sizeX = width;
	img->sizeY = height;
	img->pixelFormat = format;
	img->location = location;
	img->data = calloc(height, (size_t)img->realSizeX * osl_pixelWidth[format] / 8);
	if (!img->data) {
		free(img);
		return NULL;
	}
	liveImages++;
	return img;
}

OSL_PALETTE *oslCreatePalette(int count, short format) {
	OSL_PALETTE *pal = calloc(1, sizeof(*pal));
	if (!pal)
		return NULL;
	pal->data = calloc(count, sizeof(u32));
	if (!pal->data) {
		free(pal);
		return NULL;
	}
	pal->nElements = count;
	pal->pixelFormat = format;
	livePalettes++;
	return pal;
}

void oslDeleteImage(OSL_IMAGE *img) {
	if (!img)
		return;
	if (img->palette) {
		free(img->palette->data);
		free(img->palette);
		livePalettes--;
	}
	free(img->data);
	free(img);
	liveImages--;
}

int oslConvertColor(int dst, int src, int color) {
	u32 r = color & 255, g = (color >> 8) & 255, b = (color >> 16) & 255, a = (u32)color >> 24;
	CHECK_EQ(src, OSL_PF_8888);
	switch (dst) {
	case OSL_PF_5650:
		return (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
	case OSL_PF_5551:
		return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((a >> 7) << 15);
	case OSL_PF_4444:
		return (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((a >> 4) << 12);
	default:
		CHECK_EQ(dst, OSL_PF_8888);
		return color;
	}
}

OSL_IMAGE *oslConvertImageTo(OSL_IMAGE *img, int location, int format) {
	conversions++;
	CHECK_EQ(img->pixelFormat, OSL_PF_8888);
	CHECK_EQ(img->location, OSL_IN_RAM);
	conversionPixel = ((u32 *)img->data)[0];
	if (failConversion)
		return NULL;
	OSL_IMAGE *converted = oslCreateImage(img->sizeX, img->sizeY, location, format);
	if (converted)
		oslDeleteImage(img);
	return converted;
}

int oslImageLocationIsSwizzled(int location) {
	return location & OSL_SWIZZLED;
}

void oslSwizzleImage(OSL_IMAGE *img) {
}

void oslUncacheImage(OSL_IMAGE *img) {
}

void oslHandleLoadNoFailError(const char *filename) {
}

/* Small GIF89a fixtures with one LZW sub-block per frame. */
typedef struct {
	u8 data[2048];
	int size, width, height;
} Gif;

static void putByte(Gif *gif, int byte) {
	assert(gif->size < sizeof(gif->data));
	gif->data[gif->size++] = byte;
}

static u32 color(int index, int alpha) {
	return RGBA(index, 255 - index, 128, alpha);
}

static void putColorTable(Gif *gif, int bits) {
	if (!bits)
		return;
	for (int i = 0; i < (1 << bits); i++) {
		putByte(gif, i);
		putByte(gif, 255 - i);
		putByte(gif, 128);
	}
}

static Gif header(int width, int height, int tableBits) {
	Gif gif = { "GIF89a", 6, width, height };
	putByte(&gif, width);
	putByte(&gif, width >> 8);
	putByte(&gif, height);
	putByte(&gif, height >> 8);
	putByte(&gif, tableBits ? 0x80 | (tableBits - 1) : 0);
	putByte(&gif, 0);
	putByte(&gif, 0);
	putColorTable(&gif, tableBits);
	return gif;
}

static void gce(Gif *gif, int length, int enabled, int index) {
	u8 payload[] = { enabled, 0, 0, index };
	putByte(gif, 0x21);
	putByte(gif, 0xf9);
	putByte(gif, length);
	for (int i = 0; i < length; i++)
		putByte(gif, payload[i]);
	if (length)
		putByte(gif, 0);
}

static void frame(Gif *gif, int localBits, int interlaced, int minCodeSize, const u8 *pixels) {
	putByte(gif, 0x2c);
	for (int i = 0; i < 4; i++)
		putByte(gif, 0); // left and top
	putByte(gif, gif->width);
	putByte(gif, gif->width >> 8);
	putByte(gif, gif->height);
	putByte(gif, gif->height >> 8);
	putByte(gif, (interlaced ? 0x40 : 0) | (localBits ? 0x80 | (localBits - 1) : 0));
	putColorTable(gif, localBits);

	// Clear before each literal so every code has the same bit width.
	int clear = 1 << minCodeSize;
	int count = gif->width * gif->height;
	int codeBits = minCodeSize + 1;
	int bytes = ((2 * count + 1) * codeBits + 7) / 8;
	assert(bytes <= 255);
	putByte(gif, minCodeSize);
	putByte(gif, bytes);
	unsigned int pending = 0;
	int bits = 0;
	for (int i = 0; i <= 2 * count; i++) {
		int code = i == 2 * count ? clear + 1 : (i & 1 ? pixels[i / 2] : clear);
		pending |= (unsigned int)code << bits;
		bits += codeBits;
		while (bits >= 8) {
			putByte(gif, pending & 255);
			pending >>= 8;
			bits -= 8;
		}
	}
	if (bits)
		putByte(gif, pending);
	putByte(gif, 0);
}

static OSL_IMAGE *load(Gif *gif, int format) {
	oslSetTempFileData(gif->data, gif->size, &VF_MEMORY);
	OSL_IMAGE *img = oslLoadImageFileGIF(oslGetTempFileName(), OSL_IN_VRAM | OSL_UNSWIZZLED, format);
	oslSetTempFileData(NULL, 0, NULL);
	return img;
}

static void release(OSL_IMAGE *img) {
	oslDeleteImage(img);
	CHECK_EQ(liveImages, 0);
	CHECK_EQ(livePalettes, 0);
}

static void expectFailure(Gif *gif, int format) {
	OSL_IMAGE *img = load(gif, format);
	CHECK(img == NULL);
	release(img);
}

static void directFormats(void) {
	const u8 pixels[] = { 2, 1, 3, 1, 2, 0 };
	Gif gif = header(3, 2, 2);
	frame(&gif, 0, 0, 2, pixels);
	putByte(&gif, 0x3b);
	osl_colorKeyEnabled = 1;
	osl_colorKeyValue = color(2, 255);
	for (int format = OSL_PF_5650; format <= OSL_PF_8BIT; format++) {
		OSL_IMAGE *img = load(&gif, format);
		CHECK(img != NULL);
		if (!img)
			continue;
		CHECK_EQ(img->sizeX, 3);
		CHECK_EQ(img->sizeY, 2);
		CHECK_EQ(img->pixelFormat, format);
		CHECK_EQ(img->location, OSL_IN_VRAM);
		if (format >= OSL_PF_4BIT) {
			CHECK(img->palette != NULL);
			if (img->palette) {
				CHECK_EQ(img->palette->nElements, 4);
				for (int i = 0; i < 4; i++)
					CHECK_EQ(((u32 *)img->palette->data)[i], color(i, i == 2 ? 0 : 255));
			}
		}
		for (int y = 0; y < 2; y++) {
			u8 *row = (u8 *)oslGetImageLine(img, y);
			for (int x = 0; x < 3; x++) {
				int index = pixels[3 * y + x];
				u32 expected = color(index, index == 2 ? 0 : 255);
				if (format == OSL_PF_4BIT)
					CHECK_EQ((row[x / 2] >> (4 * (x & 1))) & 15, index);
				else if (format == OSL_PF_8BIT)
					CHECK_EQ(row[x], index);
				else if (format == OSL_PF_8888)
					CHECK_EQ(((u32 *)row)[x], expected);
				else
					CHECK_EQ(((u16 *)row)[x], oslConvertColor(format, OSL_PF_8888, expected));
			}
		}
		release(img);
	}
	CHECK_EQ(conversions, 0);
	osl_colorKeyEnabled = 0;
}

static void interlacedRows(void) {
	const u8 order[] = { 0, 8, 4, 2, 6, 1, 3, 5, 7, 9 };
	Gif gif = header(1, 10, 4);
	frame(&gif, 0, 1, 4, order);
	putByte(&gif, 0x3b);
	OSL_IMAGE *img = load(&gif, OSL_PF_8888);
	CHECK(img != NULL);
	if (img) {
		for (int y = 0; y < 10; y++)
			CHECK_EQ(*(u32 *)oslGetImageLine(img, y), color(y, 255));
	}
	release(img);
}

static void checkPixel(Gif *gif, u32 expected) {
	putByte(gif, 0x3b);
	OSL_IMAGE *img = load(gif, OSL_PF_8888);
	CHECK(img != NULL);
	if (img)
		CHECK_EQ(*(u32 *)img->data, expected);
	release(img);
	gif->size--;
}

static void frameTransparency(void) {
	const u8 pixels[] = { 1 };
	Gif gif = header(1, 1, 1);
	gce(&gif, 4, 1, 1);
	frame(&gif, 0, 0, 2, pixels);
	checkPixel(&gif, color(1, 0));
	frame(&gif, 0, 0, 2, pixels);
	checkPixel(&gif, color(1, 255));

	for (int length = 0; length <= 4; length += 2) {
		gif = header(1, 1, 1);
		gce(&gif, length, length != 4, 0);
		frame(&gif, 0, 0, 2, (u8[]) { 0 });
		checkPixel(&gif, color(0, 255));
	}

	// Only the first sub-block supplies graphics control data.
	gif = header(1, 1, 1);
	gce(&gif, 4, 1, 1);
	gif.size--; // append another sub-block before the terminator
	putByte(&gif, 4);
	putByte(&gif, 1);
	putByte(&gif, 0);
	putByte(&gif, 0);
	putByte(&gif, 0);
	putByte(&gif, 0);
	frame(&gif, 0, 0, 2, pixels);
	checkPixel(&gif, color(1, 0));
}

static void paletteFallback(void) {
	Gif gif = header(1, 1, 5);
	frame(&gif, 0, 0, 5, (u8[]) { 29 });
	putByte(&gif, 0x3b);
	OSL_IMAGE *img = load(&gif, OSL_PF_4BIT);
	CHECK(img != NULL);
	if (img) {
		CHECK_EQ(img->pixelFormat, OSL_PF_4BIT);
		CHECK_EQ(img->location, OSL_IN_VRAM);
	}
	CHECK_EQ(conversions, 1);
	CHECK_EQ(conversionPixel, color(29, 255));
	release(img);
	failConversion = 1;
	expectFailure(&gif, OSL_PF_4BIT);
	CHECK_EQ(conversions, 2);
	failConversion = 0;
}

static void unmappedPixels(void) {
	const u8 pixels[] = { 200, 255 };
	for (int previous = 0; previous <= 1; previous++) {
		Gif gif = header(2, 1, previous ? 8 : 0);
		if (previous)
			frame(&gif, 0, 0, 8, pixels);
		frame(&gif, 2, 0, 8, pixels);
		putByte(&gif, 0x3b);
		OSL_IMAGE *img = load(&gif, OSL_PF_8888);
		CHECK(img != NULL);
		if (img) {
			CHECK_EQ(((u32 *)img->data)[0], 0);
			CHECK_EQ(((u32 *)img->data)[1], 0);
		}
		release(img);
		expectFailure(&gif, OSL_PF_8BIT);
		expectFailure(&gif, OSL_PF_4BIT);
	}
}

static void missingColorTable(void) {
	Gif gif = header(1, 1, 0);
	int start = gif.size;
	frame(&gif, 0, 0, 2, (u8[]) { 0 });
	putByte(&gif, 0x3b);
	expectFailure(&gif, OSL_PF_8888);
	gif.size = start;
	frame(&gif, 1, 0, 2, (u8[]) { 1 });
	frame(&gif, 0, 0, 2, (u8[]) { 0 });
	putByte(&gif, 0x3b);
	expectFailure(&gif, OSL_PF_8888);
}

static void truncatedStreams(void) {
	for (int interlaced = 0; interlaced <= 1; interlaced++) {
		Gif gif = header(2, 2, 1);
		gce(&gif, 4, 1, 1);
		const u8 pixels[] = { 0, 1, 1, 0 };
		frame(&gif, 0, interlaced, 2, pixels);
		int complete = gif.size;
		// A fully decoded frame may omit the trailer.
		OSL_IMAGE *img = load(&gif, OSL_PF_8888);
		CHECK(img != NULL);
		release(img);
		for (int cut = 1; cut < complete; cut++) {
			gif.size = cut;
			expectFailure(&gif, OSL_PF_8BIT);
		}

		// A partial second extension or frame invalidates the first frame too.
		gif.size = complete;
		gce(&gif, 4, 1, 0);
		int extensionEnd = gif.size;
		frame(&gif, 0, interlaced, 2, pixels);
		int frameEnd = gif.size;
		for (int cut = complete + 1; cut < frameEnd; cut++) {
			if (cut != extensionEnd) {
				gif.size = cut;
				expectFailure(&gif, OSL_PF_8BIT);
			}
		}
	}
}

static void fileStream(void) {
	Gif gif = header(1, 1, 1);
	frame(&gif, 0, 0, 2, (u8[]) { 1 });
	putByte(&gif, 0x3b);
	char name[] = "/tmp/osl_gif_XXXXXX";
	int fd = mkstemp(name);
	CHECK(fd >= 0);
	if (fd < 0)
		return;
	CHECK_EQ(write(fd, gif.data, gif.size), gif.size);
	OSL_IMAGE *img = oslLoadImageFileGIF(name, OSL_IN_RAM, OSL_PF_8888);
	CHECK(img != NULL);
	if (img)
		CHECK_EQ(*(u32 *)img->data, color(1, 255));
	release(img);
	CHECK_EQ(ftruncate(fd, gif.size - 3), 0);
	img = oslLoadImageFileGIF(name, OSL_IN_RAM, OSL_PF_8888);
	CHECK(img == NULL);
	release(img);
	close(fd);
	unlink(name);
}

static int readErrorAtEnd(void *buf, size_t size, size_t n, VIRTUAL_FILE *f) {
	int bytes = vfsMemRead(buf, size, n, f);
	return bytes ? bytes : -1;
}

static void readErrorAfterFrame(void) {
	Gif gif = header(1, 1, 1);
	frame(&gif, 0, 0, 2, (u8[]) { 1 });
	vfsMemory.fRead = readErrorAtEnd;
	expectFailure(&gif, OSL_PF_8888);
	vfsMemory.fRead = vfsMemRead;
}

static void trailingBytesAfterFrame(void) {
	const u8 trailing[] = { 0x00, 0xff };
	for (size_t i = 0; i < sizeof(trailing); i++) {
		Gif gif = header(1, 1, 1);
		frame(&gif, 0, 0, 2, (u8[]) { 1 });
		putByte(&gif, trailing[i]);
		OSL_IMAGE *img = load(&gif, OSL_PF_8888);
		CHECK(img != NULL);
		if (img)
			CHECK_EQ(*(u32 *)img->data, color(1, 255));
		release(img);
	}

	Gif empty = header(1, 1, 1);
	putByte(&empty, 0x00);
	expectFailure(&empty, OSL_PF_8888);
}

static void invalidArguments(void) {
	Gif gif = header(1, 1, 1);
	frame(&gif, 0, 0, 2, (u8[]) { 0 });
	putByte(&gif, 0x3b);
	expectFailure(&gif, -1);
	expectFailure(&gif, OSL_PF_8BIT + 1);
	expectFailure(&gif, 99);
	CHECK(oslLoadImageFileGIF(NULL, OSL_IN_RAM, OSL_PF_8888) == NULL);
}

int main(void) {
	VirtualFileInit();
	directFormats();
	interlacedRows();
	frameTransparency();
	paletteFallback();
	unmappedPixels();
	missingColorTable();
	invalidArguments();
	truncatedStreams();
	fileStream();
	readErrorAfterFrame();
	trailingBytesAfterFrame();
	return TEST_RESULT();
}
