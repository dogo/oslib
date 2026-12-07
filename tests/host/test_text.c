#include "oslib.h"
#include "test.h"
#include <stdint.h>

const u8 osl_pixelWidth[6] = { 16, 16, 16, 32, 4, 8 };
OSL_IMAGE *osl_curBuf = NULL;
int osl_textureEnabled = 0;
int osl_intraInit = 0;

// Recorded draw operations from text rendering
static char drawnChars[512];
static short drawnX[512];
static short drawnY[512];
static int drawnCount = 0;
static int fillRectCalls = 0;
static int lastFillY0 = -1, lastFillY1 = -1;
static OSL_FAST_VERTEX_COLOR32 vertexScratch[2];
static char intraPrintLog[512];
static int intraPrintCalls = 0;
static int intraMeasureCalls = 0;

static int intraLoadCalls;
static int intraLiveCount;
static int intraUnloadCalls;
static uintptr_t lastUnloadedFont;
static unsigned short nextIntraHeight;
static int intraStyleCalls;
static intraFont *lastStyledFont;
static int intraColumnCalls;
static float lastColumnY;
static const char *lastColumnText;

static void resetDrawLog(void) {
	drawnCount = 0;
	drawnChars[0] = '\0';
	fillRectCalls = 0;
	lastFillY0 = -1;
	lastFillY1 = -1;
	intraPrintLog[0] = '\0';
	intraPrintCalls = 0;
	intraMeasureCalls = 0;
}

// Stubs for PSP GU / drawing / intraFont
void oslHandleLoadNoFailError(const char *filename) {
	(void)filename;
}

void *sceGuGetMemory(int size) {
	(void)size;
	return vertexScratch;
}

void sceGuDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices) {
	(void)prim;
	(void)count;
	(void)indices;
	if ((vtype & GU_TEXTURE_16BIT) && osl_curFont && osl_curFont->charPositions) {
		const OSL_FAST_VERTEX_COLOR32 *v = (const OSL_FAST_VERTEX_COLOR32 *)vertices;
		// Reverse-map (u, v) back to the character code for verification
		int c = (v[0].u / 8) + (v[0].v / 8) * 64;
		if (drawnCount < (int)sizeof(drawnChars) - 1) {
			drawnX[drawnCount] = v[0].x;
			drawnY[drawnCount] = v[0].y;
			drawnChars[drawnCount++] = (char)c;
			drawnChars[drawnCount] = '\0';
		}
	}
}

void sceKernelDcacheWritebackRange(const void *p, unsigned int size) {
	(void)p; (void)size;
}

void sceKernelDcacheWritebackInvalidateRange(const void *p, unsigned int size) {
	(void)p; (void)size;
}

static int enableFontAlloc = 0;

OSL_IMAGE *oslCreateImage(int larg, int haut, short location, short pixelFormat) {
	if (!enableFontAlloc) {
		(void)larg; (void)haut; (void)location; (void)pixelFormat;
		return NULL;
	}
	OSL_IMAGE *img = calloc(1, sizeof(*img));
	if (!img) return NULL;
	img->sizeX = img->realSizeX = img->sysSizeX = larg;
	img->sizeY = img->realSizeY = img->sysSizeY = haut;
	img->location = location;
	img->pixelFormat = pixelFormat;
	img->totalSize = (larg * osl_pixelWidth[pixelFormat] >> 3) * haut;
	img->data = calloc(1, img->totalSize > 0 ? (size_t)img->totalSize : 1);
	if (!img->data) {
		free(img);
		return NULL;
	}
	return img;
}

void oslDeleteImage(OSL_IMAGE *img) {
	if (!img) return;
	if (img->palette) {
		free(img->palette->data);
		free(img->palette);
	}
	free(img->data);
	free(img);
}

OSL_PALETTE *oslCreatePalette(int nElements, short pixelFormat) {
	if (!enableFontAlloc) {
		(void)nElements; (void)pixelFormat;
		return NULL;
	}
	OSL_PALETTE *pal = calloc(1, sizeof(*pal));
	if (!pal) return NULL;
	pal->nElements = nElements;
	pal->pixelFormat = pixelFormat;
	pal->data = calloc(1, (size_t)((nElements * osl_pixelWidth[pixelFormat]) >> 3));
	if (!pal->data) {
		free(pal);
		return NULL;
	}
	return pal;
}

int oslBlendColor(OSL_COLOR color) {
	return (int)color;
}

void oslSetTexture(OSL_IMAGE *img) {
	(void)img;
}

void oslEnableTexturing(void) {
	osl_textureEnabled = 1;
}

void oslDisableTexturing(void) {
	osl_textureEnabled = 0;
}

void oslSyncDrawing(void) {
}

void oslFlushDataCache(void) {
}

void oslDrawFillRect(int x0, int y0, int x1, int y1, OSL_COLOR color) {
	(void)x0; (void)x1; (void)color;
	fillRectCalls++;
	lastFillY0 = y0;
	lastFillY1 = y1;
}

void oslCls(void) {
}

int intraFontInit(void) {
	return 1;
}

void intraFontShutdown(void) {
}

intraFont *intraFontLoad(const char *filename, unsigned int options) {
	intraLoadCalls++;
	CHECK(filename != NULL);
	if (!nextIntraHeight) {
		return NULL;
	}
	intraFont *font = calloc(1, sizeof(*font));
	if (font) {
		font->texYSize = nextIntraHeight;
		font->options = options;
		intraLiveCount++;
	}
	return font;
}

void intraFontUnload(intraFont *font) {
	CHECK(font != NULL);
	lastUnloadedFont = (uintptr_t)font;
	intraUnloadCalls++;
	intraLiveCount--;
	free(font);
}

void intraFontSetStyle(intraFont *font, float size, unsigned int color, unsigned int shadowColor, float angle, unsigned int options) {
	CHECK(font != NULL);
	intraStyleCalls++;
	lastStyledFont = font;
	(void)size; (void)color; (void)shadowColor; (void)angle; (void)options;
}

void intraFontSetAltFont(intraFont *font, intraFont *alt) {
	font->altFont = alt;
}

float intraFontPrint(intraFont *font, float x, float y, const char *text) {
	(void)font; (void)x; (void)y;
	intraPrintCalls++;
	size_t cur = strlen(intraPrintLog);
	size_t len = strlen(text);
	if (cur + len < sizeof(intraPrintLog)) {
		memcpy(intraPrintLog + cur, text, len + 1);
	}
	return 0.0f;
}

float intraFontPrintColumn(intraFont *font, float x, float y, float width, const char *text) {
	CHECK(font != NULL);
	(void)width;
	intraColumnCalls++;
	lastColumnY = y;
	lastColumnText = text;
	return x + 10.0f;
}

float intraFontMeasureText(intraFont *font, const char *text) {
	(void)font;
	intraMeasureCalls++;
	// Count UTF-8 code points (only non-continuation bytes start a character);
	// a split 2-byte sequence produces a trailing lead byte in call 1 and an
	// orphan continuation byte in call 2, so check intactness directly.
	float width = 0.0f;
	for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
		if ((*p & 0xC0) != 0x80) {
			width += 8.0f;
		}
	}
	return width;
}

// Helper to build a heap-backed 8x8 fixed-width OFT font (ASan redzones around charWidths)
static OSL_FONT makeTestFont(void) {
	OSL_FONT font;
	memset(&font, 0, sizeof(font));
	font.fontType = OSL_FONT_OFT;
	font.charWidth = 8;
	font.charHeight = 8;
	font.charWidths = (unsigned char *)malloc(256);
	font.charPositions = (unsigned short *)malloc(256 * sizeof(unsigned short));
	for (int i = 0; i < 256; i++) {
		font.charWidths[i] = 8;
		font.charPositions[i] = (unsigned short)((i % 64) * 8 + ((i / 64) << OSL_TEXT_TEXDECAL));
	}
	return font;
}

static void freeTestFont(OSL_FONT *font) {
	free(font->charWidths);
	free(font->charPositions);
}

// 1. oslDrawTextBoxByWords: 50+ char words must not overflow buffer[50] or desync text/text2
static void textBoxByWordsHandlesLongWords(void) {
	OSL_FONT font = makeTestFont();
	oslSetFont(&font);

	// Exactly 50 chars (used to lack NUL terminator)
	char word50[51];
	memset(word50, 'A', 50);
	word50[50] = '\0';
	resetDrawLog();
	oslDrawTextBoxByWords(0, 0, 480, 272, word50, 0);
	CHECK_EQ(drawnCount, 50);
	CHECK(strcmp(drawnChars, word50) == 0);

	// 60-char word followed by a space and a second word: must stay in sync and draw everything
	char longInput[80];
	for (int i = 0; i < 60; i++)
		longInput[i] = (char)('a' + (i % 26));
	strcpy(longInput + 60, " TAIL");

	char expected[80];
	memcpy(expected, longInput, 60);
	strcpy(expected + 60, "TAIL"); // space advances x without drawing a glyph

	resetDrawLog();
	oslDrawTextBoxByWords(0, 0, 480, 272, longInput, 0);
	CHECK_EQ(drawnCount, 64);
	CHECK(strcmp(drawnChars, expected) == 0);

	// 10 chars + space (88px) + 50-char word (400px) in a 480px box: the complete 50-char word
	// does not fit on line 0 (88 + 400 > 480), so all 50 glyphs must wrap together to line 1 (y = 8)
	char wrapInput[80];
	memcpy(wrapInput, "0123456789 ", 11);
	memset(wrapInput + 11, 'A', 50);
	wrapInput[61] = '\0';

	resetDrawLog();
	oslDrawTextBoxByWords(0, 0, 480, 272, wrapInput, 0);
	CHECK_EQ(drawnCount, 60);
	for (int i = 0; i < 10; i++) {
		CHECK_EQ(drawnX[i], i * 8);
		CHECK_EQ(drawnY[i], 0);
	}
	for (int i = 0; i < 50; i++) {
		CHECK_EQ(drawnX[10 + i], i * 8);
		CHECK_EQ(drawnY[10 + i], 8);
	}

	// Height-limit exit with a long word must not leak the heap buffer
	resetDrawLog();
	oslDrawTextBoxByWords(0, 0, 100, 4, longInput, 0);
	CHECK_EQ(drawnCount, 0);

	// UTF-8 intraFont: 48 ASCII chars + 2-byte UTF-8 "é" (\xC3\xA9) must be measured and drawn
	// in a single intact call without splitting the multibyte sequence at byte 49
	intraFont fakeIntra = { .texYSize = 8, .options = 0, .altFont = NULL };
	OSL_FONT intra = makeTestFont();
	intra.fontType = OSL_FONT_INTRA;
	intra.intra = &fakeIntra;
	oslSetFont(&intra);

	char utf8Word[51];
	memset(utf8Word, 'a', 48);
	utf8Word[48] = (char)0xC3;
	utf8Word[49] = (char)0xA9;
	utf8Word[50] = '\0';

	resetDrawLog();
	oslDrawTextBoxByWords(0, 0, 480, 272, utf8Word, 0);
	CHECK_EQ(intraMeasureCalls, 1);
	CHECK_EQ(intraPrintCalls, 1);
	CHECK(strcmp(intraPrintLog, utf8Word) == 0);

	freeTestFont(&intra);
	oslSetFont(&font);

	// NULL guards
	oslDrawTextBoxByWords(0, 0, 100, 100, NULL, 0);
	oslSetFont(NULL);
	oslDrawTextBoxByWords(0, 0, 100, 100, "hello", 0);

	freeTestFont(&font);
}

// 2. oslDrawTextBox and oslGetTextBoxHeight: bytes >= 0x80 must not sign-extend to negative indices
static void textBoxHandlesHighBitChars(void) {
	OSL_FONT font = makeTestFont();
	oslSetFont(&font);

	// Leading space triggers the word-measurement loop with bytes >= 0x80 (Latin-1 "éàü")
	const char *text = "a \xE9\xE0\xFC";

	resetDrawLog();
	oslDrawTextBox(0, 0, 32, 64, text, 0);
	// "a" (8px) + " " + 3 chars (32px) > 32 -> wraps before "\xE9\xE0\xFC"
	CHECK_EQ(drawnCount, 4);
	CHECK_EQ((unsigned char)drawnChars[0], 'a');
	CHECK_EQ((unsigned char)drawnChars[1], 0xE9);
	CHECK_EQ((unsigned char)drawnChars[2], 0xE0);
	CHECK_EQ((unsigned char)drawnChars[3], 0xFC);

	int hWrap = oslGetTextBoxHeight(32, 64, text, 0);
	CHECK_EQ(hWrap, 16);

	int hSingle = oslGetTextBoxHeight(80, 64, text, 0);
	CHECK_EQ(hSingle, 8);

	oslSetFont(NULL);
	freeTestFont(&font);
}

// 3. oslConsolePrint: scrolling must copy rows [charHeight..sizeY) up to [0..sizeY-charHeight)
static void consolePrintScrollsBuffer(void) {
	OSL_FONT font = makeTestFont();
	osl_sceFont = &font;
	oslSetFont(&font);

	enum { W = 64, H = 16 };
	u32 *pixels = (u32 *)malloc(W * H * sizeof(u32));
	for (int y = 0; y < H; y++) {
		u32 marker = (y < 8) ? 0x11111111u : 0x22222222u;
		for (int x = 0; x < W; x++)
			pixels[y * W + x] = marker;
	}

	OSL_IMAGE buf;
	memset(&buf, 0, sizeof(buf));
	buf.data = pixels;
	buf.sizeX = W;
	buf.sizeY = H;
	buf.realSizeX = W;
	buf.realSizeY = H;
	buf.totalSize = W * H * (int)sizeof(u32);
	buf.location = OSL_IN_VRAM;
	buf.pixelFormat = OSL_PF_8888;

	osl_curBuf = &buf;
	osl_consolePosX = 0;
	osl_consolePosY = 8; // on the last line; a newline triggers scroll

	resetDrawLog();
	oslConsolePrint("\n");

	// Top half (rows 0..7) must now hold what was in the bottom half (rows 8..15)
	int topMatches = 1;
	for (int i = 0; i < W * 8; i++) {
		if (pixels[i] != 0x22222222u) {
			topMatches = 0;
			break;
		}
	}
	CHECK(topMatches);
	CHECK_EQ(osl_consolePosX, 0);
	CHECK_EQ(osl_consolePosY, 8);
	CHECK_EQ(fillRectCalls, 1);
	CHECK_EQ(lastFillY0, 8);
	CHECK_EQ(lastFillY1, 16);

	osl_curBuf = NULL;
	osl_sceFont = NULL;
	oslSetFont(NULL);
	free(pixels);
	freeTestFont(&font);
}

static void intraFontRejectsNullInputs(void) {
	OSL_FONT missing = { .fontType = OSL_FONT_INTRA };
	OSL_FONT oft = { .fontType = OSL_FONT_OFT };
	intraFont fakeIntra = { 0 };
	OSL_FONT valid = { .fontType = OSL_FONT_INTRA, .intra = &fakeIntra };
	int loadCalls = intraLoadCalls;
	int styleCalls = intraStyleCalls;
	int columnCalls = intraColumnCalls;

	CHECK(oslLoadIntraFontFile(NULL, 0) == NULL);
	oslLoadAltIntraFontFile(NULL, "alt.pgf");
	oslLoadAltIntraFontFile(&oft, "alt.pgf");
	oslLoadAltIntraFontFile(&missing, "alt.pgf");
	oslLoadAltIntraFontFile(&valid, NULL);
	CHECK_EQ(intraLoadCalls, loadCalls);

	oslIntraFontSetStyle(NULL, 1, 0, 0, 0, 0);
	oslIntraFontSetStyle(&missing, 1, 0, 0, 0, 0);
	CHECK_EQ(intraStyleCalls, styleCalls);

	CHECK(oslIntraFontPrintColumn(NULL, 0, 0, 20, "A") == 0.0f);
	CHECK(oslIntraFontPrintColumn(&missing, 0, 0, 20, "A") == 0.0f);
	CHECK(oslIntraFontPrintColumn(&valid, 0, 0, 20, NULL) == 0.0f);

	resetDrawLog();
	oslSetFont(&missing);
	oslDrawChar(0, 0, 'A');
	oslDrawString(0, 0, "A");
	oslDrawStringLimited(0, 0, 20, "A");
	CHECK_EQ(oslGetStringWidth("A"), 0);
	oslSetFont(&valid);
	oslDrawString(0, 0, NULL);
	oslDrawStringLimited(0, 0, 20, NULL);
	CHECK_EQ(oslGetStringWidth(NULL), 0);
	oslSetFont(NULL);
	CHECK_EQ(intraPrintCalls, 0);
	CHECK_EQ(intraMeasureCalls, 0);
	CHECK_EQ(intraColumnCalls, columnCalls);

	oslDeleteFont(NULL);
	int unloadCalls = intraUnloadCalls;
	for (int withWidths = 0; withWidths <= 1; withWidths++) {
		OSL_FONT *font = malloc(sizeof(*font));
		*font = missing;
		if (withWidths) {
			font->charWidths = malloc(256);
		}
		oslDeleteFont(font);
	}
	CHECK_EQ(intraUnloadCalls, unloadCalls);
}

static void intraFontReplacesAlternate(void) {
	const unsigned int encoding = 0xFF;
	nextIntraHeight = 8;
	OSL_FONT *font = oslLoadIntraFontFile("main.pgf", INTRAFONT_CACHE_ALL | encoding);
	CHECK(font != NULL);
	if (!font) {
		return;
	}
	CHECK_EQ(intraLiveCount, 1);
	CHECK(font->charWidths != NULL);

	nextIntraHeight = 12;
	oslLoadAltIntraFontFile(font, "first.pgf");
	CHECK(font->intra->altFont != NULL);
	if (!font->intra->altFont) {
		oslDeleteFont(font);
		return;
	}
	CHECK_EQ(font->intra->altFont->options, encoding);
	CHECK_EQ(font->charHeight, 12);
	uintptr_t firstAlt = (uintptr_t)font->intra->altFont;

	int unloadCalls = intraUnloadCalls;
	nextIntraHeight = 16;
	oslLoadAltIntraFontFile(font, "second.pgf");
	intraFont *secondAlt = font->intra->altFont;
	CHECK(secondAlt != NULL);
	CHECK((uintptr_t)secondAlt != firstAlt);
	CHECK_EQ(intraUnloadCalls, unloadCalls + 1);
	CHECK(lastUnloadedFont == firstAlt);
	CHECK_EQ(intraLiveCount, 2);
	CHECK_EQ(font->charHeight, 16);

	nextIntraHeight = 0;
	oslLoadAltIntraFontFile(font, "missing.pgf");
	CHECK(font->intra->altFont == secondAlt);
	CHECK_EQ(intraUnloadCalls, unloadCalls + 1);
	CHECK_EQ(font->charHeight, 16);

	const char *text = "A";
	int columnCalls = intraColumnCalls;
	CHECK(oslIntraFontPrintColumn(font, 2, 3, 20, text) == 12.0f);
	CHECK_EQ(intraColumnCalls, columnCalls + 1);
	CHECK(lastColumnY == 12.0f);
	CHECK(lastColumnText == text);

	int styleCalls = intraStyleCalls;
	oslIntraFontSetStyle(font, 2, 0, 0, 0, 0);
	CHECK_EQ(intraStyleCalls, styleCalls + 2);
	CHECK(lastStyledFont == secondAlt);

	oslDeleteFont(font);
	CHECK_EQ(intraUnloadCalls, unloadCalls + 3);
	CHECK_EQ(intraLiveCount, 0);
}

static void oftLoaderValidation(void) {
	VirtualFileInit();
	enableFontAlloc = 1;

	// Minimal valid 1-bit OFT file with a 5-character filename ("a.oft")
	const int lineWidth = 1, charHeight = 8;
	const size_t dataSize = (size_t)lineWidth * (size_t)charHeight * 256u;
	size_t fileSize = sizeof(OSL_FONT_FORMAT_HEADER) + dataSize;
	unsigned char *buf = calloc(1, fileSize);
	CHECK(buf != NULL);
	if (buf) {
		OSL_FONT_FORMAT_HEADER hdr;
		memset(&hdr, 0, sizeof(hdr));
		memcpy(hdr.strVersion, "OSLFont v01", 12);
		hdr.pixelFormat = 1;
		hdr.variableWidth = 0;
		hdr.charWidth = 8;
		hdr.charHeight = charHeight;
		hdr.lineWidth = lineWidth;
		hdr.addedSpace = 0;
		hdr.paletteCount = 0;
		memcpy(buf, &hdr, sizeof(hdr));

		OSL_VIRTUALFILENAME vfShort = { "a.oft", buf, (int)fileSize, &VF_MEMORY };
		oslAddVirtualFileList(&vfShort, 1);
		OSL_FONT *font = oslLoadFontFile("a.oft");
		CHECK(font != NULL);
		oslDeleteFont(font);
		oslRemoveVirtualFileList(&vfShort, 1);

		// Truncated glyph data must be rejected rather than reading partial uninitialized memory
		OSL_VIRTUALFILENAME vfTrunc = { "trunc.oft", buf, (int)(sizeof(hdr) + 16), &VF_MEMORY };
		oslAddVirtualFileList(&vfTrunc, 1);
		CHECK(oslLoadFontFile("trunc.oft") == NULL);
		oslRemoveVirtualFileList(&vfTrunc, 1);

		// Overflowing lineWidth * charHeight * 256 must be rejected
		hdr.lineWidth = 0x1000000;
		hdr.charHeight = 16;
		memcpy(buf, &hdr, sizeof(hdr));
		OSL_VIRTUALFILENAME vfOverflow = { "over.oft", buf, (int)sizeof(hdr), &VF_MEMORY };
		oslAddVirtualFileList(&vfOverflow, 1);
		CHECK(oslLoadFontFile("over.oft") == NULL);
		oslRemoveVirtualFileList(&vfOverflow, 1);

		// Non-positive dimensions must be rejected
		hdr.lineWidth = 1;
		hdr.charHeight = 0;
		memcpy(buf, &hdr, sizeof(hdr));
		OSL_VIRTUALFILENAME vfZero = { "zero.oft", buf, (int)sizeof(hdr), &VF_MEMORY };
		oslAddVirtualFileList(&vfZero, 1);
		CHECK(oslLoadFontFile("zero.oft") == NULL);
		oslRemoveVirtualFileList(&vfZero, 1);

		// Direct oslLoadFont with paletteCount > 0 and paletteData == NULL must not dereference NULL
		OSL_FONTINFO fi;
		memset(&fi, 0, sizeof(fi));
		fi.pixelFormat = 1;
		fi.charWidth = 8;
		fi.charHeight = charHeight;
		fi.lineWidth = lineWidth;
		fi.fontdata = buf + sizeof(hdr);
		fi.paletteCount = 4;
		fi.paletteData = NULL;
		OSL_FONT *nullPalFont = oslLoadFont(&fi);
		CHECK(nullPalFont != NULL);
		oslDeleteFont(nullPalFont);

		free(buf);
	}

	enableFontAlloc = 0;
}

int main(int argc, char **argv) {
	const char *only = (argc > 1) ? argv[1] : NULL;
	if (!only || !strcmp(only, "words"))
		textBoxByWordsHandlesLongWords();
	if (!only || !strcmp(only, "highbit"))
		textBoxHandlesHighBitChars();
	if (!only || !strcmp(only, "scroll"))
		consolePrintScrollsBuffer();
	if (!only || !strcmp(only, "alternate"))
		intraFontReplacesAlternate();
	if (!only || !strcmp(only, "intrafont"))
		intraFontRejectsNullInputs();
	if (!only || !strcmp(only, "oft"))
		oftLoaderValidation();
	return TEST_RESULT();
}
