// Device test: OSLib's PNG/JPEG/GIF loaders, loading into OSL_PF_8888, must
// produce the pixels ImageMagick decodes from the same file (<name>.rgba, see
// gen.sh). JPEG decoders may round differently, so JPEG allows +-4 per channel;
// libpng strips 16-bit channels by truncating where ImageMagick rounds: +-1.
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <oslib/oslib.h>

PSP_MODULE_INFO("imgload", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(4 * 1024);

#define MAXW 600

static FILE *f;

static unsigned char want[MAXW * 24 * 4];

static void checkSized(const char *name, const char *ext, int tol, int W, int H) {
	char file[32], ref[32];
	snprintf(file, sizeof(file), "%s.%s", name, ext);
	snprintf(ref, sizeof(ref), "%s.rgba", name);
	FILE *r = fopen(ref, "rb");
	int got = r ? fread(want, 1, W * H * 4, r) : 0;
	if (r) fclose(r);

	OSL_IMAGE *img = oslLoadImageFile(file, OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8888);
	if (!img || got != W * H * 4 || img->sizeX != W || img->sizeY != H) {
		fprintf(f, "%-16s load failed FAIL\n", file);
		if (img) oslDeleteImage(img);
		return;
	}
	int badColour = 0, badAlpha = 0, fx = -1, fy = -1;
	u32 fgot = 0, fwant = 0;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			u32 p = oslGetImagePixel(img, x, y);
			const unsigned char *w = want + (y * W + x) * 4;
			int colour = 0;
			for (int c = 0; c < 3; c++)
				colour |= abs((int)((p >> (c * 8)) & 0xff) - w[c]) > tol;
			int alpha = ((p >> 24) & 0xff) != w[3];
			badColour += colour;
			badAlpha += alpha;
			if ((colour || alpha) && fx < 0) {
				fx = x; fy = y; fgot = p; fwant = w[0] | w[1] << 8 | w[2] << 16 | (u32)w[3] << 24;
			}
		}
	oslDeleteImage(img);
	fprintf(f, "%-16s colour %3d/%d alpha %3d/%d wrong", file, badColour, W * H, badAlpha, W * H);
	if (fx >= 0) fprintf(f, " (first %d,%d got %08lx want %08lx)", fx, fy, fgot, fwant);
	fprintf(f, " %s\n", badColour || badAlpha ? "FAIL" : "PASS");
}

static void check(const char *name, const char *ext, int tol) {
	checkSized(name, ext, tol, 32, 24);
}

// With a colour key set, grey PNGs must key out the same pixels as RGB ones: the white column.
static void colourKey(const char *file) {
	const int W = 32, H = 24;
	oslSetTransparentColor(RGB(255, 255, 255));
	OSL_IMAGE *img = oslLoadImageFile((char *)file, OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8888);
	oslDisableTransparentColor();
	int keyed = 0, others = 0;
	for (int y = 0; img && y < H; y++)
		for (int x = 0; x < W; x++) {
			int clear = !(oslGetImagePixel(img, x, y) >> 24);
			if (x == W - 1) keyed += clear;
			else others += clear;
		}
	if (img) oslDeleteImage(img);
	fprintf(f, "%-16s colour key: %d/%d white keyed, %d others %s\n", file, keyed, H, others,
	        img && keyed == H && !others ? "PASS" : "FAIL");
}

// Formats the loader can't decode must fail cleanly
static void rejected(const char *file) {
	OSL_IMAGE *img = oslLoadImageFile((char *)file, OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8888);
	fprintf(f, "%-16s -> %s %s\n", file, img ? "image" : "NULL", img ? "FAIL" : "PASS");
	if (img) oslDeleteImage(img);
}

static void checkWritePngRoundtrip(const char *name, int format) {
	char srcFile[32], outFile[32], ref[32];
	snprintf(srcFile, sizeof(srcFile), "%s.png", name);
	snprintf(outFile, sizeof(outFile), "out_%s.png", name);
	snprintf(ref, sizeof(ref), "%s.rgba", name);
	FILE *r = fopen(ref, "rb");
	int got = r ? fread(want, 1, 32 * 24 * 4, r) : 0;
	if (r) fclose(r);

	OSL_IMAGE *src = oslLoadImageFilePNG(srcFile, OSL_IN_RAM | OSL_SWIZZLED, format);
	int wrote = src ? oslWriteImageFilePNG(src, outFile, OSL_WRI_ALPHA) : 0;
	if (src) oslDeleteImage(src);

	OSL_IMAGE *img = wrote ? oslLoadImageFilePNG(outFile, OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8888) : NULL;
	remove(outFile);
	if (!img || got != 32 * 24 * 4 || img->sizeX != 32 || img->sizeY != 24) {
		fprintf(f, "write %-10s roundtrip failed FAIL\n", srcFile);
		if (img) oslDeleteImage(img);
		return;
	}
	int bad = 0;
	for (int y = 0; y < 24; y++)
		for (int x = 0; x < 32; x++) {
			u32 p = oslGetImagePixel(img, x, y);
			const unsigned char *w = want + (y * 32 + x) * 4;
			u32 fwant = w[0] | (w[1] << 8) | (w[2] << 16) | ((u32)w[3] << 24);
			if (p != fwant) bad++;
		}
	oslDeleteImage(img);
	fprintf(f, "write %-10s %3d/768 wrong %s\n", srcFile, bad, bad == 0 ? "PASS" : "FAIL");
}

static void checkWritePngErrors(void) {
	OSL_IMAGE *img = oslLoadImageFilePNG("rgba8.png", OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8888);
	int mirroredRes = -1, shortWriteRes = -1, negOffsetRes = -1, negPalRes = -1;
	if (img) {
		unsigned char tiny[16];
		oslSetTempFileData(tiny, sizeof(tiny), &VF_MEMORY);
		shortWriteRes = oslWriteImageFilePNG(img, oslGetTempFileName(), OSL_WRI_ALPHA);
		oslSetTempFileData(NULL, 0, NULL);

		img->offsetX0 = -0.5f;
		negOffsetRes = oslWriteImageFilePNG(img, "out_negoff.png", OSL_WRI_ALPHA);
		remove("out_negoff.png");
		img->offsetX0 = 0.0f;

		oslMirrorImageH(img);
		mirroredRes = oslWriteImageFilePNG(img, "out_mirrored.png", OSL_WRI_ALPHA);
		remove("out_mirrored.png");
		oslDeleteImage(img);
	}
	OSL_IMAGE *pal = oslLoadImageFilePNG("pal8.png", OSL_IN_RAM | OSL_UNSWIZZLED, OSL_PF_8BIT);
	if (pal && pal->palette) {
		short orig = pal->palette->nElements;
		pal->palette->nElements = -1;
		negPalRes = oslWriteImageFilePNG(pal, "out_negpal.png", OSL_WRI_ALPHA);
		remove("out_negpal.png");
		pal->palette->nElements = orig;
	}
	if (pal) oslDeleteImage(pal);
	fprintf(f, "write short      -> %d %s\n", shortWriteRes, shortWriteRes == 0 ? "PASS" : "FAIL");
	fprintf(f, "write mirrored   -> %d %s\n", mirroredRes, mirroredRes == 0 ? "PASS" : "FAIL");
	fprintf(f, "write neg offset -> %d %s\n", negOffsetRes, negOffsetRes == 0 ? "PASS" : "FAIL");
	fprintf(f, "write neg pal    -> %d %s\n", negPalRes, negPalRes == 0 ? "PASS" : "FAIL");
}

static void checkCreateImageOverflow(void) {
	OSL_IMAGE *big = oslCreateImage(16385, 8192, OSL_IN_RAM, OSL_PF_8888);
	int savedAlign = osl_alignBuffer;
	osl_alignBuffer = 1;
	OSL_IMAGE *roundOverflow = oslCreateImage(32764, 16386, OSL_IN_RAM, OSL_PF_8888);
	osl_alignBuffer = savedAlign;
	int ok = (!big && !roundOverflow);
	fprintf(f, "create overflow  -> %s %s\n", ok ? "NULL" : "image", ok ? "PASS" : "FAIL");
	if (big) oslDeleteImage(big);
	if (roundOverflow) oslDeleteImage(roundOverflow);
}

static void checkInvalidJpgFormat(void) {
	OSL_IMAGE *a = oslLoadImageFileJPG("jpeg.jpg", OSL_IN_RAM | OSL_UNSWIZZLED, -1);
	OSL_IMAGE *b = oslLoadImageFileJPG("jpeg.jpg", OSL_IN_RAM | OSL_UNSWIZZLED, 99);
	fprintf(f, "jpeg invalid pf  -> %s %s\n", (!a && !b) ? "NULL" : "image", (!a && !b) ? "PASS" : "FAIL");
	if (a) oslDeleteImage(a);
	if (b) oslDeleteImage(b);
}

int main() {
	oslInit(0);
	oslInitGfx(OSL_PF_8888, 1);
	f = fopen("result.txt", "w");
	setvbuf(f, NULL, _IONBF, 0);
	check("rgba8", "png", 0);
	check("rgb8", "png", 0);
	check("rgba16", "png", 1);
	check("interlaced", "png", 0);
	check("pal8", "png", 0);
	check("pal8t", "png", 0);
	check("pal4", "png", 0);
	check("gray8", "png", 0);
	check("graya8", "png", 0);
	check("gray4", "png", 0);
	check("gray16", "png", 1);
	check("graya16", "png", 1);
	check("grayt", "png", 0); // tRNS on a mid grey
	check("jpeg", "jpg", 4);
	check("progressive", "jpg", 4);
	check("gif", "gif", 0);
	check("jpeg95", "jpg", 4);
	check("jpeg100", "jpg", 4);
	check("grayjpg", "jpg", 4); // one component
	rejected("cmyk.jpg");
	checkSized("wide", "png", 0, 600, 24);
	colourKey("rgb8.png");
	colourKey("gray8.png");
	checkWritePngRoundtrip("pal8", OSL_PF_8BIT);
	checkWritePngRoundtrip("pal4", OSL_PF_4BIT);
	checkWritePngErrors();
	checkCreateImageOverflow();
	checkInvalidJpgFormat();
	rejected("corrupt.jpg");
	fclose(f);
	oslEndGfx();
	sceKernelExitGame();
	return 0;
}
