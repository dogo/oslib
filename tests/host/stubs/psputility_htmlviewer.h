#ifndef OSL_HOST_PSPUTILITY_HTMLVIEWER_H
#define OSL_HOST_PSPUTILITY_HTMLVIEWER_H

#include <psputility.h>

#define PSP_UTILITY_HTMLVIEWER_COOKIEMODE_DEFAULT 0
#define PSP_UTILITY_HTMLVIEWER_TEXTSIZE_NORMAL 1

typedef struct {
	pspUtilityDialogCommon base;
	void *memaddr;
	unsigned int memsize;
	char *initialurl, *homeurl, *dldirname;
	unsigned int numtabs, cookiemode, textsize;
	unsigned int displaymode, options, interfacemode, connectmode;
} pspUtilityHtmlViewerParam;

int sceUtilityHtmlViewerInitStart(pspUtilityHtmlViewerParam *params);
int sceUtilityHtmlViewerShutdownStart(void);
int sceUtilityHtmlViewerUpdate(int n);
int sceUtilityHtmlViewerGetStatus(void);

#endif
