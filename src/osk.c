#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <limits.h>
#include <stdint.h>
#include <psputility.h>

#include "oslib.h"
#include "osk.h"

unsigned short *intext = NULL;
unsigned short *desc = NULL;
OSL_KEYBOARD *osl_osk = NULL;  // Pointer to the currently active OSL_KEYBOARD

OSL_KEYBOARD *oslInitOskEx(int nData, int language) {
	int count = oslMax(1, nData);
	if ((size_t)count > (size_t)INT_MAX / sizeof(SceUtilityOskData)) return NULL;

	size_t dataBytes = (size_t)count * sizeof(SceUtilityOskData);
	OSL_KEYBOARD *kbd = (OSL_KEYBOARD *)malloc(sizeof(OSL_KEYBOARD));
	if (!kbd) return NULL;

	memset(kbd, 0, sizeof(OSL_KEYBOARD));
	kbd->oskParams.base.size = sizeof(SceUtilityOskParams);

	if (language >= 0) {
		kbd->oskParams.base.language = language;
	} else {
		sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &kbd->oskParams.base.language);
	}

	sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN, &kbd->oskParams.base.buttonSwap);

	kbd->oskParams.base.graphicsThread = 17;
	kbd->oskParams.base.accessThread = 19;
	kbd->oskParams.base.fontThread = 18;
	kbd->oskParams.base.soundThread = 16;
	kbd->oskParams.datacount = count;
	kbd->oskParams.data = (SceUtilityOskData *)malloc(dataBytes);

	if (!kbd->oskParams.data) {
		free(kbd);
		return NULL;
	}

	memset(kbd->oskParams.data, 0, dataBytes);
	return kbd;
}

int oslInitOskDataEx(OSL_KEYBOARD *kbd, int idx, unsigned short *desc, unsigned short *intext, int textLimit, int linesNumber) {
	if (!kbd || !kbd->oskParams.data || idx < 0 || idx >= kbd->oskParams.datacount) return 0;

	if (textLimit < 0 || textLimit == INT_MAX || (size_t)textLimit >= SIZE_MAX / sizeof(unsigned short))
		return 0;
	if (oslOskIsActiveEx(kbd) && sceUtilityOskGetStatus() > PSP_UTILITY_DIALOG_NONE)
		return 0;

	size_t outBytes = ((size_t)textLimit + 1) * sizeof(unsigned short);
	unsigned short *outtext = (unsigned short *)malloc(outBytes);
	if (!outtext) return 0;

	SceUtilityOskData *oskData = &kbd->oskParams.data[idx];
	free(oskData->outtext); // set up again: the previous text buffer is ours too
	memset(oskData, 0, sizeof(SceUtilityOskData));

	oskData->language = PSP_UTILITY_OSK_LANGUAGE_DEFAULT;
	oskData->lines = linesNumber;
	oskData->unk_24 = 1;
	oskData->desc = desc;
	oskData->intext = intext;
	oskData->outtextlength = textLimit;
	oskData->outtextlimit = textLimit;
	oskData->outtext = outtext;
	memset(outtext, 0, outBytes);

	return 1;
}

int oslActivateOskEx(OSL_KEYBOARD *kbd, int waitcycle) {
	if (!kbd) return -1;

	for (;;) {
		if (osl_osk == kbd) return 0;
		if (!osl_osk && sceUtilityOskGetStatus() <= PSP_UTILITY_DIALOG_NONE) {
			osl_osk = kbd;
			int ret = sceUtilityOskInitStart(&kbd->oskParams);
			if (ret < 0) osl_osk = NULL;
			return ret;
		}
		if (!waitcycle || osl_quit) return -2;
		sceDisplayWaitVblankStart();
	}
}

int oslOskIsActiveEx(OSL_KEYBOARD *kbd) {
	return (kbd && (kbd == osl_osk));
}

void oslDeActivateOskEx(OSL_KEYBOARD *kbd) {
	if (oslOskIsActiveEx(kbd) && sceUtilityOskGetStatus() <= PSP_UTILITY_DIALOG_NONE) {
		osl_osk = NULL;
	}
}

int oslOskGetResultEx(OSL_KEYBOARD *kbd, int idx) {
	if (!kbd) return 0;
	if (!kbd->oskParams.data || idx < 0 || idx >= kbd->oskParams.datacount) {
		return kbd->oskParams.base.result;
	}
	return kbd->oskParams.data[idx].result;
}

unsigned short *oslOskOutTextEx(OSL_KEYBOARD *kbd, int idx) {
	if (!kbd || !kbd->oskParams.data || idx < 0 || idx >= kbd->oskParams.datacount) {
		return NULL;
	}
	return kbd->oskParams.data[idx].outtext;
}

void oslEndOskEx(OSL_KEYBOARD *kbd) {
	if (!kbd) return;

	oslDeActivateOskEx(kbd);
	if (oslOskIsActiveEx(kbd)) return;

	if (kbd->oskParams.data) {
		for (int i = 0; i < kbd->oskParams.datacount; i++) {
			free(kbd->oskParams.data[i].outtext);
		}
		free(kbd->oskParams.data);
	}
	free(kbd);
}

void oslInitOsk(char *descStr, char *initialStr, int textLimit, int linesNumber, int language) {
	if (intext || desc || osl_osk || sceUtilityOskGetStatus() > PSP_UTILITY_DIALOG_NONE) return;

	if (!initialStr) initialStr = "";
	if (!descStr) descStr = "";
	size_t inLen = strlen(initialStr);
	size_t descLen = strlen(descStr);
	if (inLen >= SIZE_MAX / sizeof(unsigned short) || descLen >= SIZE_MAX / sizeof(unsigned short))
		return;

	intext = (unsigned short *)malloc((inLen + 1) * sizeof(unsigned short));
	desc = (unsigned short *)malloc((descLen + 1) * sizeof(unsigned short));

	if (!intext || !desc) {
		free(intext);
		free(desc);
		intext = desc = NULL;
		return;
	}

	for (size_t i = 0; i <= inLen; i++) {
		intext[i] = (unsigned char)initialStr[i];
	}

	for (size_t i = 0; i <= descLen; i++) {
		desc[i] = (unsigned char)descStr[i];
	}

	OSL_KEYBOARD *kbd = oslInitOskEx(1, language);
	if (!kbd || !oslInitOskDataEx(kbd, 0, desc, intext, textLimit, linesNumber) || (oslActivateOskEx(kbd, 0) < 0)) {
		oslEndOskEx(kbd);
		free(intext);
		free(desc);
		intext = desc = NULL;
	}
}

void oslDrawOsk() {
	switch (sceUtilityOskGetStatus()) {
	case PSP_UTILITY_DIALOG_VISIBLE:
		sceDisplayWaitVblankStart();
		sceDisplayWaitVblankStart();
		sceGuFinish();
		sceGuSync(0, 0);
		sceUtilityOskUpdate(2);
		sceGuStart(GU_DIRECT, osl_list);
		oslSetAlpha(OSL_FX_RGBA, 0xff);
		break;
	case PSP_UTILITY_DIALOG_QUIT:
		sceUtilityOskShutdownStart();
		break;
	default:
		break;
	}
}

int oslOskIsActive() {
	return oslOskIsActiveEx(osl_osk);
}

int oslGetOskStatus() {
	return sceUtilityOskGetStatus();
}

int oslOskGetResult() {
	return oslOskGetResultEx(osl_osk, 0);
}

void oslOskGetText(char *text) {
	if (!text) return;

	int j = 0;
	const unsigned short *outtext = oslOskOutTextEx(osl_osk, 0);
	if (outtext) {
		for (int i = 0; outtext[i]; i++) {
			if (outtext[i] != '\n' && outtext[i] != '\r') {
				text[j] = outtext[i];
				j++;
			}
		}
	}
	text[j] = '\0';
}

void oslOskGetTextUCS2(unsigned short *text) {
	if (!text) return;

	int j = 0;
	const unsigned short *outtext = oslOskOutTextEx(osl_osk, 0);
	if (outtext) {
		for (int i = 0; outtext[i]; i++) {
			if (outtext[i] != '\n' && outtext[i] != '\r') {
				text[j] = outtext[i];
				j++;
			}
		}
	}
	text[j] = 0;
}

void oslEndOsk() {
	if (sceUtilityOskGetStatus() > PSP_UTILITY_DIALOG_NONE) return;

	free(intext);
	free(desc);
	intext = NULL;
	desc = NULL;
	oslEndOskEx(osl_osk);
}
