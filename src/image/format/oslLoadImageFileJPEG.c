#include "../../oslib.h"
#include <jpeglib.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>

struct osl_jpeg_error_mgr {
	struct jpeg_error_mgr pub;
	jmp_buf setjmp_buffer;
};

static void osl_jpeg_error_exit(j_common_ptr cinfo) {
	struct osl_jpeg_error_mgr *myerr = (struct osl_jpeg_error_mgr *)cinfo->err;
	longjmp(myerr->setjmp_buffer, 1);
}

static int oslDecodeJpeg(struct jpeg_decompress_struct *cinfo,
                         struct osl_jpeg_error_mgr *jerr,
                         FILE *infile,
                         int imgLocation,
                         int pixelFormat,
                         OSL_IMAGE **outImg,
                         unsigned char **outRowBuf) {
	if (setjmp(jerr->setjmp_buffer)) {
		return 0;
	}

	jpeg_create_decompress(cinfo);
	jpeg_stdio_src(cinfo, infile);
	if (jpeg_read_header(cinfo, TRUE) != JPEG_HEADER_OK) {
		return 0;
	}

	// The loop below reads RGB triplets: libjpeg expands grey to them, but can't convert CMYK
	cinfo->out_color_space = JCS_RGB;

	if (cinfo->image_width == 0 || cinfo->image_height == 0 ||
	    cinfo->image_width > UINT16_MAX || cinfo->image_height > UINT16_MAX ||
	    (cinfo->num_components != 1 && cinfo->num_components != 3)) {
		return 0;
	}

	int width = (int)cinfo->image_width;
	int height = (int)cinfo->image_height;
	OSL_IMAGE *img = oslCreateImage(width, height, imgLocation, pixelFormat);
	if (!img) {
		return 0;
	}
	*outImg = img;

	jpeg_start_decompress(cinfo);
	if (cinfo->output_width != (JDIMENSION)width ||
	    cinfo->output_height != (JDIMENSION)height ||
	    cinfo->output_components != 3 ||
	    cinfo->output_width > SIZE_MAX / (size_t)cinfo->output_components) {
		return 0;
	}

	unsigned char *row_buf = (unsigned char *)malloc((size_t)cinfo->output_width * (size_t)cinfo->output_components);
	if (!row_buf) {
		return 0;
	}
	*outRowBuf = row_buf;

	JSAMPROW row_pointer[1];
	row_pointer[0] = row_buf;
	while (cinfo->output_scanline < cinfo->output_height) {
		jpeg_read_scanlines(cinfo, row_pointer, 1);
		for (JDIMENSION x = 0; x < cinfo->output_width; x++) {
			unsigned int pixelValue = row_buf[x * 3] |
			                          (row_buf[x * 3 + 1] << 8) |
			                          (row_buf[x * 3 + 2] << 16) |
			                          (0xFFU << 24); // Alpha channel
			oslSetImagePixel(img, x, cinfo->output_scanline - 1,
			                 oslConvertColor(pixelFormat, OSL_PF_8888, pixelValue));
		}
	}

	free(row_buf);
	*outRowBuf = NULL;
	jpeg_finish_decompress(cinfo);
	return 1;
}

OSL_IMAGE *oslLoadImageFileJPG(char *filename, int location, int pixelFormat) {
	if (!filename || pixelFormat < OSL_PF_5650 || pixelFormat > OSL_PF_8BIT) {
		return NULL;
	}

	OSL_IMAGE *img = NULL;
	unsigned char *row_buf = NULL;
	const unsigned char *input = NULL, *input_free = NULL;
	int input_size = 0;

	// True color is mandatory for JPG!
	if (osl_pixelWidth[pixelFormat] <= 8) {
		return NULL;
	}

	// We only keep the location bits
	int imgLocation = location & OSL_LOCATION_MASK;

	VIRTUAL_FILE *f = VirtualFileOpen((void *)filename, 0, VF_AUTO, VF_O_READ);
	if (!f) {
		return NULL;
	}

	input = (const unsigned char *)oslReadEntireFileToMemory(f, &input_size);
	input_free = input;
	VirtualFileClose(f);

	if (!input || input_size <= 0) {
		free((void *)input_free);
		return NULL;
	}

	FILE *infile = fmemopen((void *)input, input_size, "rb");
	if (!infile) {
		free((void *)input_free);
		return NULL;
	}

	struct jpeg_decompress_struct cinfo;
	struct osl_jpeg_error_mgr jerr;

	memset(&cinfo, 0, sizeof(cinfo));
	cinfo.err = jpeg_std_error(&jerr.pub);
	jerr.pub.error_exit = osl_jpeg_error_exit;

	if (!oslDecodeJpeg(&cinfo, &jerr, infile, imgLocation, pixelFormat, &img, &row_buf)) {
		free(row_buf);
		if (img) {
			oslDeleteImage(img);
			img = NULL;
		}
	}

	jpeg_destroy_decompress(&cinfo);
	fclose(infile);
	free((void *)input_free);

	// Post-processing steps
	if (img != NULL && oslImageLocationIsSwizzled(location)) {
		oslSwizzleImage(img);
	}
	oslUncacheImage(img);

	if (!img) {
		oslHandleLoadNoFailError(filename);
	}

	return img;
}
