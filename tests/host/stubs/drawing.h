#ifndef OSL_HOST_DRAWING_H
#define OSL_HOST_DRAWING_H

#include <stdint.h>

typedef uint16_t u16;
typedef uint32_t OSL_COLOR;

#define OSL_PF_5650 0
#define OSL_PF_5551 1
#define OSL_PF_4444 2
#define OSL_PF_8888 3
#define OSL_PF_4BIT 4
#define OSL_PF_8BIT 5

#define OSL_IN_RAM  0
#define OSL_IN_VRAM 1
#define OSL_LOCATION_MASK 7
#define OSL_SWIZZLED 8
#define OSL_UNSWIZZLED 16

#define RGBA(r, g, b, a) (((r) & 0xffu) | (((g) & 0xffu) << 8) | (((b) & 0xffu) << 16) | (((a) & 0xffu) << 24))

#define RGB(r, g, b) RGBA(r, g, b, 0xffu)

#define GU_SPRITES      6
#define GU_TEXTURE_16BIT (2 << 0)
#define GU_COLOR_8888    (7 << 2)
#define GU_VERTEX_16BIT  (2 << 7)
#define GU_TRANSFORM_2D  (1 << 23)

typedef struct {
	unsigned int color;
	short x, y, z;
} OSL_LINE_VERTEX_COLOR32;

typedef struct {
	short u, v;
	unsigned int color;
	short x, y, z;
} OSL_FAST_VERTEX_COLOR32;

typedef struct {
	void *data;
	int nElements;
	int location;
	int pixelFormat;
} OSL_PALETTE;

typedef struct {
	void *data;
	int sizeX, sizeY;
	int realSizeX, realSizeY;
	int sysSizeX, sysSizeY;
	int totalSize;
	int location;
	int pixelFormat;
	OSL_PALETTE *palette;
#ifdef OSL_TEST_IMAGE_CORE
	int stretchX, stretchY;
	float offsetX0, offsetY0, offsetX1, offsetY1;
	int centerX, centerY;
	int angle;
	int x, y;
	int frameSizeX, frameSizeY;
	u32 flags;
#endif
} OSL_IMAGE;

extern const u8 osl_pixelWidth[6];
extern const u8 osl_paletteSizes[6];
extern int osl_colorKeyEnabled, osl_colorKeyValue;
extern OSL_IMAGE *osl_curBuf;
extern int osl_textureEnabled;
extern int osl_intraInit;
extern int osl_consolePosX, osl_consolePosY;

#define oslGetImageLine(img, y) ((char *)((img)->data) + (y) * (((img)->realSizeX * osl_pixelWidth[(img)->pixelFormat]) >> 3))
#define oslGetImagePixelAdr(img, x, y) (oslGetImageLine((img), (y)) + (((x) * osl_pixelWidth[(img)->pixelFormat]) >> 3))
#define oslAddVramPrefixPtr(adr) ((void *)((int)(adr) | 0x04000000))

void *sceGuGetMemory(int size);
void sceGuDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices);
void sceKernelDcacheWritebackRange(const void *p, unsigned int size);
void sceKernelDcacheWritebackInvalidateRange(const void *p, unsigned int size);

OSL_IMAGE *oslCreateImage(int larg, int haut, short location, short pixelFormat);
void oslDeleteImage(OSL_IMAGE *img);
OSL_IMAGE *oslLoadImageFileGIF(char *filename, int location, int pixelFormat);
OSL_IMAGE *oslConvertImageTo(OSL_IMAGE *img, int location, int pixelFormat);
int oslConvertColor(int pfDst, int pfSrc, int color);
int oslImageLocationIsSwizzled(int location);
void oslSwizzleImage(OSL_IMAGE *img);
void oslUncacheImage(OSL_IMAGE *img);
OSL_PALETTE *oslCreatePalette(int nElements, short pixelFormat);
int oslBlendColor(OSL_COLOR color);
void oslSetTexture(OSL_IMAGE *img);
void oslEnableTexturing(void);
void oslDisableTexturing(void);
void oslSyncDrawing(void);
void oslFlushDataCache(void);
void oslDrawFillRect(int x0, int y0, int x1, int y1, OSL_COLOR color);
void oslCls(void);

#ifdef OSL_TEST_DIALOGS
#define GU_DIRECT 0
#define OSL_FX_RGBA 0
extern unsigned int *osl_list;
extern OSL_IMAGE osl_defaultBufferImage;
#define OSL_DEFAULT_BUFFER (&osl_defaultBufferImage)

int sceGuFinish(void);
int sceGuSync(int mode, int what);
void sceGuStart(int mode, void *list);
void oslSetAlpha(u32 mode, u32 coeff);
void oslStartDrawing(void);
void oslEndDrawing(void);
void oslCopyImageTo(OSL_IMAGE *dst, OSL_IMAGE *src);
void oslClearScreen(int color);
#endif

#ifdef OSL_TEST_MESSAGEBOX
extern OSL_IMAGE osl_secondaryBufferImage;
extern int osl_ditheringEnabled, osl_isDrawingStarted;

#define OSL_SECONDARY_BUFFER (&osl_secondaryBufferImage)
#define oslGetDrawBuffer() osl_curBuf
#define oslResetScreenClipping() oslSetScreenClipping(0, 0, osl_curBuf->sizeX, osl_curBuf->sizeY)

void oslStartDrawing(void);
void oslEndDrawing(void);
void oslSetDrawBuffer(OSL_IMAGE *img);
void oslSetDithering(int enabled);
void oslSetScreenClipping(int x0, int y0, int x1, int y1);
void oslDrawGradientRect(int x0, int y0, int x1, int y1, OSL_COLOR c0, OSL_COLOR c1, OSL_COLOR c2, OSL_COLOR c3);
void oslDrawRect(int x0, int y0, int x1, int y1, OSL_COLOR color);
void oslDrawLine(int x0, int y0, int x1, int y1, OSL_COLOR color);
#endif

#ifdef OSL_TEST_IMAGE_CORE
#include <stdbool.h>

#define OSL_IN_NONE 2
#define OSL_SLICE_SIZE 64
#define OSL_TW_CLAMP 0

#define GU_TRIANGLE_STRIP 4
#define GU_TEXTURE_32BITF (3 << 0)
#define GU_VERTEX_32BITF  (3 << 7)

#define RGB16(r, g, b) ((u16)((((b) >> 3) << 11) | (((g) >> 2) << 5) | ((r) >> 3)))
#define RGBA15(r, g, b, a) ((u16)((((a) >> 7) << 15) | (((b) >> 3) << 10) | (((g) >> 3) << 5) | ((r) >> 3)))
#define RGBA12(r, g, b, a) ((u16)((((a) >> 4) << 12) | (((b) >> 4) << 8) | (((g) >> 4) << 4) | ((r) >> 4)))

typedef struct {
	float u, v;
	float x, y, z;
} OSL_PRECISE_VERTEX;

#define OSL_IMAGE_SWIZZLED 1
#define OSL_IMAGE_COPY 2
#define OSL_IMAGE_AUTOSTRIP 4

#define oslImageIsSwizzled(img) (((img)->flags & OSL_IMAGE_SWIZZLED) != 0)
#define oslImageIsSwizzledSet(img, v) do { if (v) (img)->flags |= OSL_IMAGE_SWIZZLED; else (img)->flags &= ~OSL_IMAGE_SWIZZLED; } while (0)
#define oslImageIsCopy(img) (((img)->flags & OSL_IMAGE_COPY) != 0)
#define oslImageIsCopySet(img, v) do { if (v) (img)->flags |= OSL_IMAGE_COPY; else (img)->flags &= ~OSL_IMAGE_COPY; } while (0)
#define oslImageSetAutoStrip(img, v) do { if (v) (img)->flags |= OSL_IMAGE_AUTOSTRIP; else (img)->flags &= ~OSL_IMAGE_AUTOSTRIP; } while (0)

#define oslUncacheData(ptr, size) sceKernelDcacheWritebackInvalidateRange((ptr), (unsigned int)(size))
#define oslUncacheImageData(img) oslUncacheData((img)->data, (img)->totalSize)

extern int osl_alignBuffer;
extern OSL_PALETTE *osl_curPalette;
extern void *osl_curTexture;
extern bool osl_currentTexWrapU, osl_currentTexWrapV;
extern int osl_isDrawingStarted;

void *oslAllocImageData(OSL_IMAGE *img, int location);
void oslFreeImageData(OSL_IMAGE *img);
void oslSetImageTile(OSL_IMAGE *img, int offsetX0, int offsetY0, int offsetX1, int offsetY1);
void oslSetImageTileSize(OSL_IMAGE *img, int offsetX0, int offsetY0, int width, int height);
void oslSetImageFrame(OSL_IMAGE *img, int frame);
int oslGetImagePixel(OSL_IMAGE *img, int x, int y);
void oslSetImagePixel(OSL_IMAGE *img, int x, int y, int color);
int oslConvertColorEx(OSL_PALETTE *pal, int pfDst, int pfSrc, int color);
OSL_PALETTE *oslCreatePaletteEx(int size, int location, short pixelFormat);
void oslDeletePalette(OSL_PALETTE *p);
void oslUncachePalette(OSL_PALETTE *pal);
int oslGetPaletteColor(OSL_PALETTE *p, int index);
void oslSwizzleImageTo(OSL_IMAGE *imgDst, OSL_IMAGE *imgSrc);
void oslUnswizzleImage(OSL_IMAGE *img);
void oslScaleImage(OSL_IMAGE *dstImg, OSL_IMAGE *srcImg, int newX, int newY, int newWidth, int newHeight);
OSL_IMAGE *oslScaleImageCreate(OSL_IMAGE *img, short newLocation, int newWidth, int newHeight, short newPixelFormat);
void oslDrawImage(OSL_IMAGE *img);
void oslDrawImageBig(OSL_IMAGE *img);
void oslSetTextureWrap(bool u, bool v);
void oslFasterMemset(uint64_t *dst, uint64_t *src, u32 length);
void sceDmacMemcpy(void *dst, const void *src, int size);
void sceGuClutMode(int cpsm, int shift, int mask, int a3);
void sceGuClutLoad(int num_blocks, const void *cbp);
void sceGuTexMode(int tpsm, int maxmips, int a2, int swizzle);
void sceGuTexImage(int mipmap, int width, int height, int tbw, const void *tbp);
OSL_IMAGE *oslLoadImageFilePNG(char *filename, int location, int volatile pixelFormat);
#endif

#endif
