#include "oslib.h"
#include "gif_lib.h"

typedef struct {
	VIRTUAL_FILE *file;
	int readError;
} GifInput;

static int fnGifReadFunc(GifFileType *gif, GifByteType *buf, int count) {
	GifInput *input = gif->UserData;
	if (count <= 0)
		return 0;
	int bytesRead = VirtualFileRead(buf, 1, count, input->file);
	if (bytesRead < 0) {
		input->readError = 1;
		return 0;
	}
	return bytesRead;
}

static int readExtension(GifFileType *gif, int *transparentColor) {
	GifByteType *block;
	int code;
	if (DGifGetExtension(gif, &code, &block) == GIF_ERROR)
		return GIF_ERROR;
	if (code == GRAPHICS_EXT_FUNC_CODE && block) {
		GraphicsControlBlock gcb;
		if (DGifExtensionToGCB(block[0], block + 1, &gcb) == GIF_OK)
			*transparentColor = gcb.TransparentColor;
	}
	while (block) {
		if (DGifGetExtensionNext(gif, &block) == GIF_ERROR)
			return GIF_ERROR;
	}
	return GIF_OK;
}

static int readGifLine(GifFileType *gif, OSL_IMAGE *img, int y, GifPixelType *line, const u32 *palette) {
	if (DGifGetLine(gif, line, img->sizeX) == GIF_ERROR)
		return GIF_ERROR;
	void *dst = oslGetImageLine(img, y);
	for (int x = 0; x < img->sizeX; x++) {
		u8 index = line[x];
		// Paletted images only allocate ColorCount entries; reject out-of-range
		// indices so later palette lookups and 4-bit packing stay in bounds.
		// True-color formats map them to 0x00000000 via the zeroed tempPalette.
		if (img->palette && index >= img->palette->nElements)
			return GIF_ERROR;
		switch (img->pixelFormat) {
		case OSL_PF_8888:
			((u32 *)dst)[x] = palette[index];
			break;
		case OSL_PF_8BIT:
			((u8 *)dst)[x] = index;
			break;
		case OSL_PF_4BIT:
			if (x & 1)
				((u8 *)dst)[x >> 1] |= index << 4;
			else
				((u8 *)dst)[x >> 1] = index;
			break;
		default:
			((u16 *)dst)[x] = oslConvertColor(img->pixelFormat, OSL_PF_8888, palette[index]);
			break;
		}
	}
	return GIF_OK;
}

static OSL_IMAGE *readFrame(GifFileType *gif, int location, int format, int transparentColor) {
	static const int interlacedOffset[] = { 0, 4, 2, 1 };
	static const int interlacedJumps[] = { 8, 8, 4, 2 };
	u32 tempPalette[256] = { 0 };
	u32 *palette = tempPalette;

	if (DGifGetImageHeader(gif) == GIF_ERROR)
		return NULL;
	int width = gif->Image.Width, height = gif->Image.Height;
	ColorMapObject *map = gif->Image.ColorMap ? gif->Image.ColorMap : gif->SColorMap;
	if (width <= 0 || height <= 0 || !map || !map->Colors || map->ColorCount <= 0 || map->ColorCount > 256)
		return NULL;

	// A color table that won't fit the requested format is converted after the last frame.
	if (osl_pixelWidth[format] <= 8 && map->ColorCount > (1 << osl_paletteSizes[format])) {
		format = OSL_PF_8888;
		location = OSL_IN_RAM;
	}
	OSL_IMAGE *img = oslCreateImage(width, height, location, format);
	if (!img)
		return NULL;
	GifPixelType *line = malloc((size_t)width * sizeof(*line));
	if (!line)
		goto error;
	if (osl_pixelWidth[format] <= 8) {
		img->palette = oslCreatePalette(map->ColorCount, OSL_PF_8888);
		if (!img->palette)
			goto error;
		palette = img->palette->data;
	}
	for (int i = 0; i < map->ColorCount; i++) {
		const GifColorType *c = &map->Colors[i];
		u32 rgb = RGBA(c->Red, c->Green, c->Blue, 0);
		int transparent = i == transparentColor || (osl_colorKeyEnabled && rgb == (osl_colorKeyValue & 0x00ffffff));
		palette[i] = RGBA(c->Red, c->Green, c->Blue, transparent ? 0 : 255);
	}

	int interlaced = gif->Image.Interlace;
	for (int pass = 0; pass < (interlaced ? 4 : 1); pass++) {
		int first = interlaced ? interlacedOffset[pass] : 0;
		int step = interlaced ? interlacedJumps[pass] : 1;
		for (int y = first; y < height; y += step) {
			if (readGifLine(gif, img, y, line, tempPalette) == GIF_ERROR)
				goto error;
		}
	}
	free(line);
	return img;

error:
	free(line);
	oslDeleteImage(img);
	return NULL;
}

static OSL_IMAGE *readFrames(GifFileType *gif, const GifInput *input, int location, int pixelFormat) {
	OSL_IMAGE *img = NULL;
	int transparentColor = NO_TRANSPARENT_COLOR;
	GifRecordType record;
	for (;;) {
		if (DGifGetRecordType(gif, &record) == GIF_ERROR) {
			// Keep a complete frame when the trailer is missing or replaced by
			// trailing bytes, unless an actual I/O error occurred.
			if (!input->readError)
				return img;
			break;
		}
		if (record == TERMINATE_RECORD_TYPE)
			return img;
		if (record == IMAGE_DESC_RECORD_TYPE) {
			// Only the last frame is returned.
			oslDeleteImage(img);
			img = readFrame(gif, location, pixelFormat, transparentColor);
			if (!img)
				return NULL;
			transparentColor = NO_TRANSPARENT_COLOR;
		} else if (record == EXTENSION_RECORD_TYPE && readExtension(gif, &transparentColor) == GIF_ERROR) {
			break;
		}
	}
	oslDeleteImage(img);
	return NULL;
}

OSL_IMAGE *oslLoadImageFileGIF(char *filename, int location, int pixelFormat) {
	if (!filename || pixelFormat < 0 || pixelFormat > OSL_PF_8BIT)
		return NULL;

	OSL_IMAGE *img = NULL;
	int imgLocation = location & OSL_LOCATION_MASK;
	GifInput input = { VirtualFileOpen(filename, 0, VF_AUTO, VF_O_READ), 0 };
	if (input.file) {
		GifFileType *gif = DGifOpen(&input, fnGifReadFunc, NULL);
		if (gif) {
			img = readFrames(gif, &input, imgLocation, pixelFormat);
			DGifCloseFile(gif, NULL);
		}
		VirtualFileClose(input.file);
	}

	if (img && img->pixelFormat != pixelFormat) {
		OSL_IMAGE *converted = oslConvertImageTo(img, imgLocation, pixelFormat);
		if (!converted)
			oslDeleteImage(img);
		img = converted;
	}
	if (img) {
		if (oslImageLocationIsSwizzled(location))
			oslSwizzleImage(img);
		oslUncacheImage(img);
	} else {
		oslHandleLoadNoFailError(filename);
	}
	return img;
}
