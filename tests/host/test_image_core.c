#include "oslib.h"
#include "test.h"

#include <math.h>
#include <stdarg.h>

const u8 osl_pixelWidth[6] = { 16, 16, 16, 32, 4, 8 };
const u8 osl_paletteSizes[6] = { 0, 0, 0, 0, 4, 8 };

int osl_alignBuffer = 1;
OSL_PALETTE *osl_curPalette = NULL;
void *osl_curTexture = NULL;
bool osl_currentTexWrapU = 0, osl_currentTexWrapV = 0;
int osl_isDrawingStarted = 0;
int osl_textureEnabled = 0;
void *osl_keys = NULL, *osl_remotekeys = NULL;
int osl_pad = 0, osl_remote = 0;

static int fatalCount = 0;
static int uncacheCalls = 0;
static int drawArrayCalls = 0;
static int quitCalls = 0;
static OSL_PRECISE_VERTEX vertexScratch[4];

void oslDebug(const char *format, ...) {
	(void)format;
}

void oslFatalError(const char *format, ...) {
	(void)format;
	fatalCount++;
}

void sceKernelDcacheWritebackInvalidateRange(const void *p, unsigned int size) {
	(void)p; (void)size;
	uncacheCalls++;
}

void sceKernelDcacheWritebackInvalidateAll(void) {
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

void oslEnableTexturing(void) {
	osl_textureEnabled = 1;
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
	return vertexScratch;
}

void sceGuDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices) {
	(void)prim; (void)vtype; (void)count; (void)indices; (void)vertices;
	drawArrayCalls++;
}

void oslSetImageTile(OSL_IMAGE *img, int offsetX0, int offsetY0, int offsetX1, int offsetY1) {
	img->offsetX0 = (float)offsetX0;
	img->offsetY0 = (float)offsetY0;
	img->offsetX1 = (float)offsetX1;
	img->offsetY1 = (float)offsetY1;
}

void oslSetImageTileSize(OSL_IMAGE *img, int offsetX0, int offsetY0, int width, int height) {
	oslSetImageTile(img, offsetX0, offsetY0, offsetX0 + width, offsetY0 + height);
}

int oslGetImagePixel(OSL_IMAGE *img, int x, int y) {
	if (img->pixelFormat == OSL_PF_8888) {
		return (int)((u32 *)img->data)[y * img->realSizeX + x];
	}
	if (img->pixelFormat == OSL_PF_8BIT) {
		return ((u8 *)img->data)[y * img->realSizeX + x];
	}
	return 0;
}

void oslSetImagePixel(OSL_IMAGE *img, int x, int y, int color) {
	if (img->pixelFormat == OSL_PF_8888) {
		((u32 *)img->data)[y * img->realSizeX + x] = (u32)color;
	} else if (img->pixelFormat == OSL_PF_8BIT) {
		((u8 *)img->data)[y * img->realSizeX + x] = (u8)color;
	}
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

void oslDrawImage(OSL_IMAGE *img) {
	(void)img;
}

void oslSetTextureWrap(bool u, bool v) {
	osl_currentTexWrapU = u;
	osl_currentTexWrapV = v;
}

float oslVfpu_sinf(float f1, float f2) {
	return sinf(f1) * f2;
}

float oslVfpu_cosf(float f1, float f2) {
	return cosf(f1) * f2;
}

float oslSin(float angle, float dist) {
	return sinf(angle * 0.0174532925f) * dist;
}

float oslCos(float angle, float dist) {
	return cosf(angle * 0.0174532925f) * dist;
}

void oslStartDrawing(void) {
	osl_isDrawingStarted = 1;
}

void oslEndDrawing(void) {
	osl_isDrawingStarted = 0;
}

void oslSwapBuffers(void) {
}

int sceDisplayWaitVblankStart(void) {
	return 0;
}

int sceKernelDelayThread(unsigned int delay) {
	(void)delay;
	return 0;
}

void sceKernelExitGame(void) {
	quitCalls++;
}

void sceKernelNotifyCallback(int cbid, int arg) {
	(void)cbid; (void)arg;
}

void sceKernelSleepThreadCB(void) {
}

void oslAudioVSync(void) {
}

void oslSetTextColor(OSL_COLOR color) {
	(void)color;
}

void oslSetBkColor(OSL_COLOR color) {
	(void)color;
}

void oslPrintf_xy(int x, int y, const char *fmt, ...) {
	(void)x; (void)y; (void)fmt;
}

void oslSetKeyAutorepeat(int keys, int init, int interval) {
	(void)keys; (void)init; (void)interval;
}

void VirtualFileInit(void) {
}

void emuInitGfx(void) {
}

void emuStartDrawing(void) {
}

void emuInitGL(void) {
}

static void test_palette_bounds(void) {
	CHECK(oslCreatePaletteEx(16, OSL_IN_RAM, -1) == NULL);
	CHECK(oslCreatePaletteEx(16, OSL_IN_RAM, OSL_PF_4BIT) == NULL);
	CHECK(oslCreatePaletteEx(16, OSL_IN_RAM, OSL_PF_8BIT) == NULL);
	CHECK(oslCreatePaletteEx(16, OSL_IN_RAM, 99) == NULL);
	CHECK(oslCreatePaletteEx(0, OSL_IN_RAM, OSL_PF_8888) == NULL);
	CHECK(oslCreatePaletteEx(-4, OSL_IN_RAM, OSL_PF_8888) == NULL);
	CHECK(oslCreatePaletteEx(40000, OSL_IN_RAM, OSL_PF_8888) == NULL);

	OSL_PALETTE *p = oslCreatePaletteEx(16, OSL_IN_RAM, OSL_PF_8888);
	CHECK(p != NULL);
	if (p) {
		((u32 *)p->data)[3] = 0x12345678u;
		CHECK_EQ(oslGetPaletteColor(p, 3), 0x12345678);
		CHECK_EQ(oslGetPaletteColor(p, -1), 0);
		CHECK_EQ(oslGetPaletteColor(p, 16), 0);
		CHECK_EQ(oslGetPaletteColor(NULL, 0), 0);
		oslDeletePalette(p);
	}
}

static void test_image_frame_scale_convert(void) {
	OSL_IMAGE *img = oslCreateImage(16, 16, OSL_IN_RAM, OSL_PF_8888);
	CHECK(img != NULL);
	if (!img) return;

	// Zero or oversized frame dimensions must not divide by zero
	img->frameSizeX = 0;
	img->frameSizeY = 8;
	oslSetImageFrame(img, 1);

	img->frameSizeX = 8;
	img->frameSizeY = 0;
	oslSetImageFrame(img, 1);

	img->frameSizeX = 32;
	img->frameSizeY = 8;
	oslSetImageFrame(img, 1);

	img->frameSizeX = 8;
	img->frameSizeY = 8;
	oslSetImageFrame(img, 3);
	CHECK_EQ((int)img->offsetX0, 8);
	CHECK_EQ((int)img->offsetY0, 8);

	// Invalid pixelFormat / zero dimensions in oslScaleImageCreate and oslScaleImage
	CHECK(oslScaleImageCreate(img, OSL_IN_RAM, 8, 8, -1) == NULL);
	CHECK(oslScaleImageCreate(img, OSL_IN_RAM, 8, 8, 99) == NULL);
	CHECK(oslScaleImageCreate(img, OSL_IN_RAM, 0, 8, OSL_PF_8888) == NULL);
	CHECK(oslScaleImageCreate(img, OSL_IN_RAM, 8, 0, OSL_PF_8888) == NULL);
	CHECK(oslScaleImageCreate(img, OSL_IN_RAM, -4, 8, OSL_PF_8888) == NULL);

	OSL_IMAGE *dst = oslCreateImage(16, 16, OSL_IN_RAM, OSL_PF_8888);
	CHECK(dst != NULL);
	if (dst) {
		oslScaleImage(dst, img, 0, 0, 0, 8);
		oslScaleImage(dst, img, 0, 0, 8, 0);
		oslScaleImage(dst, img, -1, 0, 4, 4);
		oslScaleImage(dst, img, 14, 0, 4, 4);
		oslDeleteImage(dst);
	}

	// Invalid inputs to oslConvertImageTo
	CHECK(oslConvertImageTo(NULL, OSL_IN_RAM, OSL_PF_8888) == NULL);
	CHECK(oslConvertImageTo(img, OSL_IN_RAM, -1) == NULL);
	CHECK(oslConvertImageTo(img, OSL_IN_RAM, 99) == NULL);

	oslDeleteImage(img);
}

static void test_swizzle_cache_and_dimensions(void) {
	OSL_IMAGE *img = oslCreateImage(16, 16, OSL_IN_RAM, OSL_PF_8888);
	CHECK(img != NULL);
	if (!img) return;

	// Swizzle and unswizzle must uncache before reading and after writing (2 calls each)
	uncacheCalls = 0;
	oslSwizzleImage(img);
	CHECK(uncacheCalls >= 2);

	uncacheCalls = 0;
	oslUnswizzleImage(img);
	CHECK(uncacheCalls >= 2);

	// Same totalSize (64*8*4 == 32*16*4) but mismatched realSizeX/realSizeY must fail
	OSL_IMAGE *wide = oslCreateImage(64, 8, OSL_IN_RAM, OSL_PF_8888);
	OSL_IMAGE *tall = oslCreateImage(32, 16, OSL_IN_RAM, OSL_PF_8888);
	CHECK(wide != NULL && tall != NULL);
	if (wide && tall) {
		CHECK_EQ(wide->totalSize, tall->totalSize);
		fatalCount = 0;
		oslSwizzleImageTo(tall, wide);
		CHECK_EQ(fatalCount, 1);

		// Matching dimensions: must uncache src before swizzling and dst after
		OSL_IMAGE *wide2 = oslCreateImage(64, 8, OSL_IN_RAM, OSL_PF_8888);
		CHECK(wide2 != NULL);
		if (wide2) {
			fatalCount = 0;
			uncacheCalls = 0;
			oslSwizzleImageTo(wide2, wide);
			CHECK_EQ(fatalCount, 0);
			CHECK(uncacheCalls >= 2);
			oslDeleteImage(wide2);
		}
	}
	oslDeleteImage(wide);
	oslDeleteImage(tall);
	oslDeleteImage(img);
}

static void test_draw_image_big_div_zero(void) {
	OSL_IMAGE *big = oslCreateImage(600, 600, OSL_IN_RAM, OSL_PF_8888);
	CHECK(big != NULL);
	if (!big) return;

	drawArrayCalls = 0;
	big->stretchX = 0;
	oslDrawImageBig(big);
	big->stretchX = 600;
	big->stretchY = 0;
	oslDrawImageBig(big);
	big->stretchY = 600;
	big->offsetX1 = big->offsetX0;
	oslDrawImageBig(big);
	big->offsetX1 = 600;
	big->offsetY1 = big->offsetY0;
	oslDrawImageBig(big);
	CHECK_EQ(drawArrayCalls, 0);

	oslDeleteImage(big);
}

static void test_core_and_nofail(void) {
	CHECK_EQ(oslGetNextPower2(0), 1);
	CHECK_EQ(oslGetNextPower2(1), 1);
	CHECK_EQ(oslGetNextPower2(5), 8);
	CHECK_EQ(oslGetNextPower2(0x40000000), 0x40000000);
	CHECK_EQ(oslGetNextPower2(0x40000001), 0x40000000);
	CHECK_EQ(oslGetNextPower2(INT_MAX), 0x40000000);

	// Out-of-bounds benchmark slots must be rejected without OOB access
	CHECK_EQ(oslMeanBenchmarkTestEx(OSL_BENCH_INIT, -1), 0);
	CHECK_EQ(oslMeanBenchmarkTestEx(OSL_BENCH_END, OSL_BENCH_SLOTS), 0);
	CHECK_EQ(oslBenchmarkTestEx(OSL_BENCH_START, -1), 0);
	CHECK_EQ(oslBenchmarkTestEx(OSL_BENCH_END, OSL_BENCH_SLOTS), 0);

	// NULL osl_noFailCallback must not crash when osl_noFail & 1 is set
	osl_noFail = 3; // trap without quitting
	osl_noFailCallback = NULL;
	quitCalls = 0;
	oslHandleLoadNoFailError("missing.dat");
	CHECK_EQ(quitCalls, 0);
	osl_noFail = 0;
}

int main(void) {
	test_palette_bounds();
	test_image_frame_scale_convert();
	test_swizzle_cache_and_dimensions();
	test_draw_image_big_div_zero();
	test_core_and_nofail();
	return TEST_RESULT();
}
