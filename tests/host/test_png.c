#include "oslib.h"
#include "test.h"

#include <png.h>

const u8 osl_pixelWidth[6] = { 16, 16, 16, 32, 4, 8 };
const u8 osl_paletteSizes[6] = { 0, 0, 0, 0, 4, 8 };

int osl_alignBuffer = 1;
int osl_colorKeyEnabled = 0, osl_colorKeyValue = 0;
OSL_PALETTE *osl_curPalette = NULL;
void *osl_curTexture = NULL;
bool osl_currentTexWrapU = 0, osl_currentTexWrapV = 0;
int osl_isDrawingStarted = 0;
int osl_textureEnabled = 0;

void oslDebug(const char *format, ...) {
	(void)format;
}

void oslFatalError(const char *format, ...) {
	(void)format;
}

void oslHandleLoadNoFailError(const char *filename) {
	(void)filename;
}

void sceKernelDcacheWritebackInvalidateRange(const void *p, unsigned int size) {
	(void)p; (void)size;
}

void sceDmacMemcpy(void *dst, const void *src, int size) {
	memcpy(dst, src, (size_t)size);
}

void *oslVramMgrAllocBlock(int blockSize) {
	(void)blockSize;
	return NULL;
}

int oslVramMgrFreeBlock(void *blockAddress, int blockSize) {
	(void)blockAddress; (void)blockSize;
	return 1;
}

int oslGetNextPower2(int val) {
	int p = 1;
	while (p < val && p < (1 << 30)) p <<= 1;
	return p;
}

void oslEnableTexturing(void) {
}

void sceGuClutMode(int cpsm, int shift, int mask, int a3) {
	(void)cpsm; (void)shift; (void)mask; (void)a3;
}

void sceGuClutLoad(int num_blocks, const void *cbp) {
	(void)num_blocks; (void)cbp;
}

void sceGuTexMode(int tpsm, int maxmips, int a2, int swizzle) {
	(void)tpsm; (void)maxmips; (void)a2; (void)swizzle;
}

void sceGuTexImage(int mipmap, int width, int height, int tbw, const void *tbp) {
	(void)mipmap; (void)width; (void)height; (void)tbw; (void)tbp;
}

void *sceGuGetMemory(int size) {
	(void)size;
	return NULL;
}

void sceGuDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices) {
	(void)prim; (void)vtype; (void)count; (void)indices; (void)vertices;
}

void oslSetImageTile(OSL_IMAGE *img, int offsetX0, int offsetY0, int offsetX1, int offsetY1) {
	(void)img; (void)offsetX0; (void)offsetY0; (void)offsetX1; (void)offsetY1;
}

void oslSetImageTileSize(OSL_IMAGE *img, int offsetX0, int offsetY0, int width, int height) {
	(void)img; (void)offsetX0; (void)offsetY0; (void)width; (void)height;
}

void oslFasterMemset(uint64_t *dst, uint64_t *src, u32 length) {
	(void)dst; (void)src; (void)length;
}

int oslGetImagePixel(OSL_IMAGE *img, int x, int y) {
	return ((u8 *)img->data)[y * img->realSizeX + x];
}

void oslSetImagePixel(OSL_IMAGE *img, int x, int y, int color) {
	((u8 *)img->data)[y * img->realSizeX + x] = (u8)color;
}

int oslConvertColor(int pfDst, int pfSrc, int color) {
	(void)pfDst; (void)pfSrc;
	return color;
}

int oslConvertColorEx(OSL_PALETTE *pal, int pfDst, int pfSrc, int color) {
	if (pal && osl_pixelWidth[pfSrc] <= 8) {
		color = oslGetPaletteColor(pal, color);
		pfSrc = pal->pixelFormat;
	}
	return oslConvertColor(pfDst, pfSrc, color);
}

OSL_PALETTE *oslCreatePalette(int nElements, short pixelFormat) {
	return oslCreatePaletteEx(nElements, OSL_IN_RAM, pixelFormat);
}

void oslSwizzleImage(OSL_IMAGE *img) {
	(void)img;
}

void oslSwizzleImageTo(OSL_IMAGE *dst, OSL_IMAGE *src) {
	(void)dst; (void)src;
}

typedef struct {
	unsigned char *buf;
	size_t len;
	size_t cap;
} MemWriter;

static void write_png_mem(png_structp png_ptr, png_bytep data, png_size_t length) {
	MemWriter *w = (MemWriter *)png_get_io_ptr(png_ptr);
	if (w->len + length > w->cap) {
		size_t newCap = (w->cap ? w->cap * 2 : 256) + length;
		unsigned char *p = realloc(w->buf, newCap);
		if (!p) png_error(png_ptr, "oom");
		w->buf = p;
		w->cap = newCap;
	}
	memcpy(w->buf + w->len, data, length);
	w->len += length;
}

static void flush_png_mem(png_structp png_ptr) {
	(void)png_ptr;
}

// Build a 2x1 8-bit paletted PNG with a 2-entry PLTE whose second pixel uses index 7 (out of bounds).
static unsigned char *make_oob_palette_png(size_t *outLen) {
	MemWriter w = { NULL, 0, 0 };
	png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	png_infop info_ptr = png_create_info_struct(png_ptr);
	if (setjmp(png_jmpbuf(png_ptr))) {
		png_destroy_write_struct(&png_ptr, &info_ptr);
		free(w.buf);
		return NULL;
	}
	png_set_write_fn(png_ptr, &w, write_png_mem, flush_png_mem);
	png_set_benign_errors(png_ptr, 1);
	png_set_IHDR(png_ptr, info_ptr, 2, 1, 8, PNG_COLOR_TYPE_PALETTE,
	             PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
	png_color pal[2] = { { 10, 20, 30 }, { 40, 50, 60 } };
	png_set_PLTE(png_ptr, info_ptr, pal, 2);
	png_write_info(png_ptr, info_ptr);
	png_byte row[2] = { 1, 7 }; // index 7 >= num_palette (2)
	png_write_row(png_ptr, row);
	png_write_end(png_ptr, NULL);
	png_destroy_write_struct(&png_ptr, &info_ptr);
	*outLen = w.len;
	return w.buf;
}

int main(void) {
	VirtualFileInit();

	size_t pngLen = 0;
	unsigned char *pngBuf = make_oob_palette_png(&pngLen);
	CHECK(pngBuf != NULL && pngLen > 33);
	if (!pngBuf) return TEST_RESULT();

	// 1. Out-of-range pixelFormat must be rejected before indexing osl_pixelWidth
	OSL_VIRTUALFILENAME vfFull = { "pal_oob.png", pngBuf, (int)pngLen, &VF_MEMORY };
	oslAddVirtualFileList(&vfFull, 1);
	CHECK(oslLoadImageFilePNG("pal_oob.png", OSL_IN_RAM | OSL_UNSWIZZLED, 99) == NULL);
	CHECK(oslLoadImageFilePNG("pal_oob.png", OSL_IN_RAM | OSL_UNSWIZZLED, -1) == NULL);

	// 2. Malformed palette index >= num_palette must not read OOB in 8-bit or 32-bit mode
	OSL_IMAGE *img8 = oslLoadImageFilePNG("pal_oob.png", OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8BIT);
	CHECK(img8 != NULL);
	if (img8) {
		CHECK_EQ(((u8 *)img8->data)[0], 1);
		CHECK(((u8 *)img8->data)[1] < img8->palette->nElements);
		oslDeleteImage(img8);
	}
	OSL_IMAGE *img32 = oslLoadImageFilePNG("pal_oob.png", OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8888);
	CHECK(img32 != NULL);
	if (img32) {
		oslDeleteImage(img32);
	}
	oslRemoveVirtualFileList(&vfFull, 1);

	// 3. Truncated PNG (past IHDR, cut mid-IDAT) must fail via png_error instead of reading garbage
	OSL_VIRTUALFILENAME vfTrunc = { "trunc.png", pngBuf, 35, &VF_MEMORY };
	oslAddVirtualFileList(&vfTrunc, 1);
	CHECK(oslLoadImageFilePNG("trunc.png", OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8888) == NULL);
	oslRemoveVirtualFileList(&vfTrunc, 1);

	free(pngBuf);
	return TEST_RESULT();
}
