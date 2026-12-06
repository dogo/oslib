// Text paths that wrote past fixed buffers: an SFont with more letters than OSL_SFONT
// holds, and the formatting macros' 1000-byte buffers. Built with -fstack-protector-all,
// so a macro that overflows its buffer ends the test before its line is finished.
#include <pspkernel.h>
#include <oslib/oslib.h>
#include <stdio.h>
#include <string.h>

PSP_MODULE_INFO("textbounds", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static FILE *f;
static char text[1501];

static void sfont(const char *file, int want) {
	fprintf(f, "%-15s ", file);
	OSL_SFONT *s = oslLoadSFontFile((char *)file, OSL_PF_8888);
	int got = s ? s->lettersCount : -1;
	int pixelOk = 1;
	if (s && want > 0 && got == want) {
		u32 px = (u32)oslGetImagePixel(s->letters[0]->letter, 0, 0);
		pixelOk = (px == 0xFFFFFFFFu);
	}
	if (s) oslDeleteSFont(s);
	fprintf(f, "-> %d letters (want %d) %s\n", got, want, (got == want && pixelOk) ? "PASS" : "FAIL");
}

static void sfontEmptySafe(void) {
	OSL_SFONT *s = oslLoadSFontFile("font0.png", OSL_PF_8888);
	int w = -1, endX = -1;
	if (s) {
		w = oslGetSFontTextWidth(s, "abc");
		endX = oslSFontDrawText(s, 10, 300, "abc");
		oslDeleteSFont(s);
	}
	fprintf(f, "font0.png       -> w=%d endX=%d %s\n", w, endX, (w == 0 && endX == 10) ? "PASS" : "FAIL");
}

// Each in its own frame: the canary is checked when it returns
__attribute__((noinline)) static void drawStringf(void) {
	oslDrawStringf(0, 300, "%s", text); // y off screen
}

__attribute__((noinline)) static void printf1500(void) {
	oslPrintf("%s", text);
}

__attribute__((noinline)) static void drawTextBoxByWordsLong(void) {
	char word[128];
	memset(word, 'x', 120);
	strcpy(word + 120, " tail");
	oslDrawTextBoxByWords(0, 300, 480, 364, word, 0);
}

static void checkConsoleScroll(void) {
	oslSyncDrawing();
	u32 *fb = (u32 *)oslGetUncachedPtr(osl_curBuf->data);
	int stride = osl_curBuf->realSizeX;
	for (int y = 0; y < osl_curBuf->sizeY; y++) {
		u32 color = (y < osl_sceFont->charHeight) ? 0xFF0000FFu : 0xFF00FF00u;
		for (int x = 0; x < osl_curBuf->sizeX; x++)
			fb[y * stride + x] = color;
	}
	oslFlushDataCache();
	osl_consolePosX = 0;
	osl_consolePosY = osl_curBuf->sizeY - osl_sceFont->charHeight;
	oslConsolePrint("\n");
	oslSyncDrawing();
	u32 topPixel = fb[0];
	fprintf(f, "oslConsolePrint scroll    -> 0x%08x (want 0xff00ff00) %s\n",
	        (unsigned int)topPixel, topPixel == 0xFF00FF00u ? "PASS" : "FAIL");
}

static void checkHighBitTextBox(void) {
	unsigned char widthsBuf[512];
	memset(widthsBuf, 200, 256);
	memset(widthsBuf + 256, 8, 256);
	OSL_FONT *oldFont = osl_curFont;
	OSL_FONT custom = *osl_sceFont;
	custom.charWidths = widthsBuf + 256;
	oslSetFont(&custom);
	int h = oslGetTextBoxHeight(60, 64, "a \xE9", 0);
	oslDrawTextBox(0, 300, 60, 364, "a \xE9", 0);
	oslSetFont(oldFont);
	fprintf(f, "oslGetTextBoxHeight 0xe9  -> %d (want 8) %s\n", h, h == 8 ? "PASS" : "FAIL");
}

int main() {
	oslInit(0);
	oslInitGfx(OSL_PF_8888, 1);
	f = fopen("result.txt", "w");
	setvbuf(f, NULL, _IONBF, 0); // keep what was written if a case crashes

	sfont("font10.png", 10);
	sfont("font10_rgb.png", 10);
	sfont("font10_gray.png", 10);
	sfont("font300.png", -1); // rejected
	sfontEmptySafe();

	memset(text, 'x', sizeof(text) - 1);
	oslStartDrawing();
	fprintf(f, "oslDrawStringf 1500 chars ");
	drawStringf();
	fprintf(f, "-> returned PASS\n");
	fprintf(f, "oslPrintf 1500 chars      ");
	printf1500();
	fprintf(f, "-> returned PASS\n");
	checkConsoleScroll();
	checkHighBitTextBox();
	fprintf(f, "oslDrawTextBoxByWords 120 ");
	drawTextBoxByWordsLong();
	fprintf(f, "-> returned PASS\n");
	oslEndDrawing();

	fprintf(f, "DONE\n");
	fclose(f);
	oslEndGfx();
	sceKernelExitGame();
	return 0;
}
