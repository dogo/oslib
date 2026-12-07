/* Host-side stand-in for the utility calls used by net.c; the test defines them. */
#ifndef OSL_HOST_PSPUTILITY_H
#define OSL_HOST_PSPUTILITY_H

#include <stdint.h>

#define PSP_NETPARAM_NAME 0
#define PSP_NETPARAM_IP 5

typedef union {
	uint32_t asUint;
	char asString[128];
} netData;

int sceUtilityCheckNetParam(int id);
int sceUtilityGetNetParam(int conf, int param, netData *data);

#ifdef OSL_TEST_DIALOGS

#define PSP_SYSTEMPARAM_ID_INT_LANGUAGE 8
#define PSP_SYSTEMPARAM_ID_INT_UNKNOWN 9

enum {
	PSP_UTILITY_DIALOG_NONE,
	PSP_UTILITY_DIALOG_INIT,
	PSP_UTILITY_DIALOG_VISIBLE,
	PSP_UTILITY_DIALOG_QUIT,
	PSP_UTILITY_DIALOG_FINISHED
};

typedef struct {
	unsigned int size;
	int language, buttonSwap;
	int graphicsThread, accessThread, fontThread, soundThread;
	int result;
} pspUtilityDialogCommon;

#define PSP_UTILITY_OSK_LANGUAGE_DEFAULT 0
enum {
	PSP_UTILITY_OSK_RESULT_UNCHANGED,
	PSP_UTILITY_OSK_RESULT_CANCELLED,
	PSP_UTILITY_OSK_RESULT_CHANGED
};

typedef struct {
	int language, lines, unk_24;
	unsigned short *desc, *intext, *outtext;
	int outtextlength, outtextlimit, result;
} SceUtilityOskData;

typedef struct {
	pspUtilityDialogCommon base;
	int datacount;
	SceUtilityOskData *data;
} SceUtilityOskParams;

#define PSP_UTILITY_MSGDIALOG_MODE_ERROR 0
#define PSP_UTILITY_MSGDIALOG_MODE_TEXT 1
#define PSP_UTILITY_MSGDIALOG_OPTION_ERROR 0
#define PSP_UTILITY_MSGDIALOG_OPTION_TEXT 1
#define PSP_UTILITY_MSGDIALOG_OPTION_YESNO_BUTTONS 0x10
#define PSP_UTILITY_MSGDIALOG_OPTION_DEFAULT_NO 0x100

typedef struct {
	pspUtilityDialogCommon base;
	int mode, options, buttonPressed;
	unsigned int errorValue;
	char message[512];
} pspUtilityMsgDialogParams;

#define PSP_NETCONF_ACTION_CONNECTAP 0

struct pspUtilityNetconfAdhoc {
	unsigned char name[8];
	unsigned int timeout;
};

typedef struct {
	pspUtilityDialogCommon base;
	int action;
	struct pspUtilityNetconfAdhoc *adhocparam;
} pspUtilityNetconfData;

int sceUtilityGetSystemParamInt(int id, int *value);
int sceUtilityOskInitStart(SceUtilityOskParams *params);
int sceUtilityOskShutdownStart(void);
int sceUtilityOskUpdate(int n);
int sceUtilityOskGetStatus(void);
int sceUtilityMsgDialogInitStart(pspUtilityMsgDialogParams *params);
void sceUtilityMsgDialogShutdownStart(void);
void sceUtilityMsgDialogUpdate(int n);
int sceUtilityMsgDialogGetStatus(void);
int sceUtilityNetconfInitStart(pspUtilityNetconfData *params);
int sceUtilityNetconfShutdownStart(void);
int sceUtilityNetconfUpdate(int n);
int sceUtilityNetconfGetStatus(void);
#endif

#endif
