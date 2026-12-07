#ifndef OSL_HOST_INTRAFONT_H
#define OSL_HOST_INTRAFONT_H

#define INTRAFONT_ALIGN_LEFT 0
#define INTRAFONT_CACHE_ALL  0x0000C000

typedef struct intraFont {
	unsigned short texYSize;
	unsigned int options;
	struct intraFont *altFont;
} intraFont;

int intraFontInit(void);
void intraFontShutdown(void);
intraFont *intraFontLoad(const char *filename, unsigned int options);
void intraFontUnload(intraFont *font);
void intraFontSetStyle(intraFont *font, float size, unsigned int color, unsigned int shadowColor, float angle, unsigned int options);
void intraFontSetAltFont(intraFont *font, intraFont *alt);
float intraFontPrint(intraFont *font, float x, float y, const char *text);
float intraFontPrintColumn(intraFont *font, float x, float y, float width, const char *text);
float intraFontMeasureText(intraFont *font, const char *text);

float intraFontPrintShadow(intraFont *font, float x, float y, const char *text);
float intraFontPrintfShadow(intraFont *font, float x, float y, const char *text, ...);
float intraFontPrintUCS2Shadow(intraFont *font, float x, float y, const unsigned short *text);
unsigned short intraFontGetID(intraFont *font, unsigned short ucs);
unsigned short intraFontSJIS2UCS2(unsigned char **text);

#endif
