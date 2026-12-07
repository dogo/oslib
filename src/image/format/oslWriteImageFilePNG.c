#include "../../oslib.h"
#include <limits.h>
#include <png.h>
#include <pngconf.h>
#include <zlib.h>
#include <zconf.h>

void oslPngFlushFn(png_structp png_ptr);

void oslPngWriteFn(png_structp png_ptr, png_bytep data, png_size_t length) {
	VIRTUAL_FILE *f = (VIRTUAL_FILE *)png_get_io_ptr(png_ptr);
	if (!f || length > INT_MAX || VirtualFileWrite(data, length, 1, f) != (int)length) {
		png_error(png_ptr, "PNG write error");
	}
}

// Take a screenshot and save it as PNG
int oslWriteImageFilePNG(OSL_IMAGE *img, const char *filename, int flags) {
	if (!img || !img->data || !filename) {
		return 0;
	}

	if (img->pixelFormat < OSL_PF_5650 || img->pixelFormat > OSL_PF_8BIT) {
		return 0;
	}

	const int isPaletted = (img->pixelFormat == OSL_PF_8BIT || img->pixelFormat == OSL_PF_4BIT);
	if (isPaletted) {
		if (!img->palette || !img->palette->data || img->palette->nElements <= 0 ||
		    img->palette->pixelFormat < OSL_PF_5650 || img->palette->pixelFormat > OSL_PF_8888) {
			return 0;
		}
	}

	if (img->sizeX == 0 || img->sizeY == 0) {
		return 0;
	}

	if (!(img->offsetX0 >= 0.0f && img->offsetX0 < (float)img->sizeX) ||
	    !(img->offsetY0 >= 0.0f && img->offsetY0 < (float)img->sizeY) ||
	    !(img->offsetX1 > img->offsetX0 && img->offsetX1 <= (float)img->sizeX) ||
	    !(img->offsetY1 > img->offsetY0 && img->offsetY1 <= (float)img->sizeY)) {
		return 0;
	}

	int x0 = (int)img->offsetX0;
	int y0 = (int)img->offsetY0;
	int x1 = (int)img->offsetX1;
	int y1 = (int)img->offsetY1;
	if (x0 < 0 || y0 < 0 || x1 <= x0 || y1 <= y0 || x1 > img->sizeX || y1 > img->sizeY) {
		return 0;
	}

	png_structp png_ptr = NULL;
	png_infop info_ptr = NULL;
	VIRTUAL_FILE * volatile f = NULL;
	u8 * volatile line = NULL;
	int width = x1 - x0;
	int height = y1 - y0;
	int r, g, b, a;
	int volatile lbSuccess = 0;
	const int saveAlpha = flags & OSL_WRI_ALPHA;

	// Flush CPU cache so uncached reads in oslGetImagePixel observe recent CPU writes
	oslUncacheImageData(img);
	if (isPaletted) {
		oslUncachePalette(img->palette);
	}

	// Open the file for writing
	f = VirtualFileOpen((void *)filename, 0, VF_AUTO, VF_O_WRITE);
	if (!f) {
		printf("Error: Could not open file %s for writing.\n", filename);
		return 0;
	}

	// Initialize PNG write structure
	png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	if (!png_ptr) {
		printf("Error: Could not create PNG write struct.\n");
		goto cleanup;
	}

	// Initialize PNG info structure
	info_ptr = png_create_info_struct(png_ptr);
	if (!info_ptr) {
		printf("Error: Could not create PNG info struct.\n");
		png_destroy_write_struct(&png_ptr, (png_infopp)NULL);
		goto cleanup;
	}

	// Set error handling for PNG writing
	if (setjmp(png_jmpbuf(png_ptr))) {
		printf("Error: PNG writing encountered an error.\n");
		goto cleanup;
	}

	// Set up custom IO functions
	png_set_write_fn(png_ptr, f, oslPngWriteFn, oslPngFlushFn);

	// Set PNG header info
	png_set_IHDR(png_ptr, info_ptr, width, height, 8,
	             saveAlpha ? PNG_COLOR_TYPE_RGBA : PNG_COLOR_TYPE_RGB,
	             PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
	png_write_info(png_ptr, info_ptr);

	// Allocate memory for one row of image data
	line = (u8 *)malloc((size_t)width * (saveAlpha ? 4 : 3));
	if (!line) {
		printf("Error: Could not allocate memory for PNG row.\n");
		goto cleanup;
	}

	// Write image data row by row
	for (int y = 0; y < height; y++) {
		int i = 0;
		for (int x = 0; x < width; x++) {
			int color = oslGetImagePixel(img, (unsigned int)(x + x0), (unsigned int)(y + y0));

			if (isPaletted) {
				if (color < 0 || color >= img->palette->nElements) {
					color = 0;
				} else {
					color = oslConvertColorEx(img->palette, OSL_PF_8888, img->pixelFormat, color);
				}
			} else {
				color = oslConvertColor(OSL_PF_8888, img->pixelFormat, color);
			}

			r = color & 0xff;
			g = (color >> 8) & 0xff;
			b = (color >> 16) & 0xff;
			a = (color >> 24) & 0xff;

			// Ensure alpha is fully opaque for formats without alpha
			if (img->pixelFormat == OSL_PF_5650)
				a = 0xff;

			// Store the pixel values in the row buffer
			line[i++] = r;
			line[i++] = g;
			line[i++] = b;
			if (saveAlpha)
				line[i++] = a;
		}

		// Write the row to the PNG file
		png_write_row(png_ptr, line);
	}

	// Finalize PNG writing
	png_write_end(png_ptr, info_ptr);
	lbSuccess = 1;

cleanup:
	// Free resources and close the file
	if (line) free(line);
	if (png_ptr) png_destroy_write_struct(&png_ptr, &info_ptr);
	if (f) VirtualFileClose(f);

	return lbSuccess;
}
