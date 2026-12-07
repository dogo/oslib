#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <errno.h>
#include <psputility.h>

#include "oslib.h"
#include "saveload.h"

SceUtilitySavedataParam savedata;
PspUtilitySavedataListSaveNewData newData;
char key[] = "QTAK319JQKJ952HA";
int saveLoadType = OSL_DIALOG_NONE;
// The copy of the data a save dialog writes; load and delete dialogs use the caller's buffer
static void *ownedDataBuf = NULL;

// The firmware reads the copy until the dialog ends: freed by oslEndSaveLoadDialog, or by the
// next dialog if the caller never ended this one
static void oslFreeSaveLoadData(void) {
	free(ownedDataBuf);
	ownedDataBuf = NULL;
}

static int oslSaveLoadIsBusy(void) {
	return sceUtilitySavedataGetStatus() > PSP_UTILITY_DIALOG_NONE;
}

static void oslCopyStrField(char *dst, size_t dstSize, const char *src, size_t srcSize) {
	if (!dst || dstSize == 0)
		return;
	if (!src || srcSize == 0) {
		dst[0] = '\0';
		return;
	}
	size_t maxLen = dstSize - 1;
	if (srcSize < maxLen)
		maxLen = srcSize;
	size_t len = 0;
	while (len < maxLen && src[len] != '\0') {
		len++;
	}
	memcpy(dst, src, len);
	dst[len] = '\0';
}

static int oslCopySaveData(struct oslSaveLoad *saveData) {
	saveLoadType = OSL_DIALOG_NONE;
	if (saveData->dataSize < 0 || (saveData->dataSize > 0 && !saveData->data)) {
		savedata.base.result = -EINVAL;
		return 0;
	}
	if (saveData->dataSize > 0) {
		ownedDataBuf = malloc((size_t)saveData->dataSize);
		if (!ownedDataBuf) {
			savedata.base.result = -ENOMEM;
			return 0;
		}
		memcpy(ownedDataBuf, saveData->data, (size_t)saveData->dataSize);
	}
	savedata.dataBuf = ownedDataBuf;
	savedata.dataBufSize = (SceSize)saveData->dataSize;
	savedata.dataSize = (SceSize)saveData->dataSize;
	return 1;
}

static void oslStartSaveLoadDialog(int type) {
	int result = sceUtilitySavedataInitStart(&savedata);
	if (result < 0) {
		oslFreeSaveLoadData();
		savedata.dataBuf = NULL;
		savedata.dataBufSize = savedata.dataSize = 0;
		savedata.base.result = result;
		saveLoadType = OSL_DIALOG_NONE;
	} else {
		saveLoadType = type;
	}
}

#if _PSP_FW_VERSION >= 200
static void oslSetSavedataKey(void) {
	memcpy(savedata.key, key, sizeof(savedata.key));
}

#endif

static void oslInitCommonSavedata(struct oslSaveLoad *data, int mode, int useNameList) {
	savedata.base.size = sizeof(SceUtilitySavedataParam);

	sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &savedata.base.language);
	sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN, &savedata.base.buttonSwap);
	savedata.base.graphicsThread = 0x11;
	savedata.base.accessThread = 0x13;
	savedata.base.fontThread = 0x12;
	savedata.base.soundThread = 0x10;

	savedata.mode = mode;
	savedata.overwrite = 1;
	savedata.focus = PSP_UTILITY_SAVEDATA_FOCUS_LATEST; // Set initial focus to the newest file (for loading)

#if _PSP_FW_VERSION >= 200
	oslSetSavedataKey();
#endif
	oslCopyStrField(savedata.gameName, sizeof(savedata.gameName), data->gameID, sizeof(data->gameID));
	oslCopyStrField(savedata.saveName, sizeof(savedata.saveName), data->saveName, sizeof(data->saveName));

	if (useNameList) {
		savedata.saveNameList = data->nameList;
	}

	oslCopyStrField(savedata.fileName, sizeof(savedata.fileName), "DATA.BIN", sizeof("DATA.BIN") - 1);
}

static void oslInitSaveDialogMode(struct oslSaveLoad *saveData, int mode, int useNameList, int focus) {
	if (oslSaveLoadIsBusy())
		return;

	oslFreeSaveLoadData();
	memset(&savedata, 0, sizeof(SceUtilitySavedataParam));
	memset(&newData, 0, sizeof(PspUtilitySavedataListSaveNewData));
	saveLoadType = OSL_DIALOG_NONE;

	if (!saveData) {
		savedata.base.result = -EINVAL;
		return;
	}

	oslInitCommonSavedata(saveData, mode, useNameList);

	// The dialog writes a copy of the data; without memory for it, no dialog starts
	if (!oslCopySaveData(saveData))
		return;

	oslCopyStrField(savedata.sfoParam.title, sizeof(savedata.sfoParam.title), saveData->gameTitle, sizeof(saveData->gameTitle));
	oslCopyStrField(savedata.sfoParam.savedataTitle, sizeof(savedata.sfoParam.savedataTitle), saveData->savedataTitle, sizeof(saveData->savedataTitle));
	oslCopyStrField(savedata.sfoParam.detail, sizeof(savedata.sfoParam.detail), saveData->detail, sizeof(saveData->detail));
	savedata.sfoParam.parentalLevel = 1;

	// No icon1
	savedata.icon1FileData.buf = NULL;
	savedata.icon1FileData.bufSize = 0;
	savedata.icon1FileData.size = 0;

	if (saveData->pic1) {
		savedata.pic1FileData.buf = saveData->pic1;
		savedata.pic1FileData.bufSize = saveData->size_pic1;
		savedata.pic1FileData.size = saveData->size_pic1;
	}

	if (saveData->icon0) {
		savedata.icon0FileData.buf = saveData->icon0;
		savedata.icon0FileData.bufSize = saveData->size_icon0;
		savedata.icon0FileData.size = saveData->size_icon0;
	}

	// No snd0
	savedata.snd0FileData.buf = NULL;
	savedata.snd0FileData.bufSize = 0;
	savedata.snd0FileData.size = 0;

	// Point into static savedata storage so newData.title stays valid if caller's struct goes out of scope
	newData.title = savedata.sfoParam.title;

	// Set new data
	savedata.newData = &newData;

	savedata.focus = focus;
	oslStartSaveLoadDialog(OSL_DIALOG_SAVE);
}

static void oslInitLoadDeleteDialogMode(struct oslSaveLoad *data, int mode, int dialogType, int useNameList) {
	if (oslSaveLoadIsBusy())
		return;

	oslFreeSaveLoadData();
	memset(&savedata, 0, sizeof(SceUtilitySavedataParam));
	saveLoadType = OSL_DIALOG_NONE;

	if (!data || data->dataSize < 0 || (data->dataSize > 0 && !data->data)) {
		savedata.base.result = -EINVAL;
		return;
	}

	oslInitCommonSavedata(data, mode, useNameList);

	savedata.dataBuf = data->data;
	savedata.dataBufSize = (SceSize)data->dataSize;
	savedata.dataSize = (SceSize)data->dataSize;

	oslStartSaveLoadDialog(dialogType);
}

void oslInitSaveDialog(struct oslSaveLoad *saveData) {
	if (!saveData) {
		oslInitMultiSaveDialog(NULL);
		return;
	}
	if (saveData->dialogType == 0) {
		oslInitMultiSaveDialog(saveData);
	} else if (saveData->dialogType == 1) {
		oslInitSingleSaveDialog(saveData);
	} else if (saveData->dialogType == 2) {
		oslInitAutoSaveDialog(saveData);
	} else {
		oslInitMultiSaveDialog(saveData);
	}
}

void oslInitMultiSaveDialog(struct oslSaveLoad *saveData) {
	oslInitSaveDialogMode(saveData, PSP_UTILITY_SAVEDATA_LISTSAVE, 1, PSP_UTILITY_SAVEDATA_FOCUS_FIRSTEMPTY);
}

void oslInitSingleSaveDialog(struct oslSaveLoad *saveData) {
	oslInitSaveDialogMode(saveData, PSP_UTILITY_SAVEDATA_SAVE, 0, PSP_UTILITY_SAVEDATA_FOCUS_LATEST);
}

void oslInitAutoSaveDialog(struct oslSaveLoad *saveData) {
	oslInitSaveDialogMode(saveData, PSP_UTILITY_SAVEDATA_AUTOSAVE, 0, PSP_UTILITY_SAVEDATA_FOCUS_LATEST);
}

void oslInitLoadDialog(struct oslSaveLoad *loadData) {
	if (!loadData) {
		oslInitMultiLoadDialog(NULL);
		return;
	}
	if (loadData->dialogType == 0) {
		oslInitMultiLoadDialog(loadData);
	} else if (loadData->dialogType == 1) {
		oslInitSingleLoadDialog(loadData);
	} else if (loadData->dialogType == 2) {
		oslInitAutoLoadDialog(loadData);
	} else {
		oslInitMultiLoadDialog(loadData);
	}
}

void oslInitMultiLoadDialog(struct oslSaveLoad *loadData) {
	oslInitLoadDeleteDialogMode(loadData, PSP_UTILITY_SAVEDATA_LISTLOAD, OSL_DIALOG_LOAD, 1);
}

void oslInitSingleLoadDialog(struct oslSaveLoad *loadData) {
	oslInitLoadDeleteDialogMode(loadData, PSP_UTILITY_SAVEDATA_LOAD, OSL_DIALOG_LOAD, 0);
}

void oslInitAutoLoadDialog(struct oslSaveLoad *loadData) {
	oslInitLoadDeleteDialogMode(loadData, PSP_UTILITY_SAVEDATA_AUTOLOAD, OSL_DIALOG_LOAD, 0);
}

void oslInitDeleteDialog(struct oslSaveLoad *deleteData) {
	oslInitLoadDeleteDialogMode(deleteData, PSP_UTILITY_SAVEDATA_LISTDELETE, OSL_DIALOG_DELETE, 1);
}

void oslDrawSaveLoad() {
	switch (sceUtilitySavedataGetStatus()) {
	case PSP_UTILITY_DIALOG_INIT:
	case PSP_UTILITY_DIALOG_VISIBLE:
		sceGuFinish();
		sceGuSync(0, 0);
		sceUtilitySavedataUpdate(1);
		sceGuStart(GU_DIRECT, osl_list);
		oslSetAlpha(OSL_FX_RGBA, 0xff);
		break;
	case PSP_UTILITY_DIALOG_QUIT:
		sceUtilitySavedataShutdownStart();
		break;
	case PSP_UTILITY_DIALOG_FINISHED:
	case PSP_UTILITY_DIALOG_NONE:
		break;
	}
}

int oslGetLoadSaveStatus() {
	return sceUtilitySavedataGetStatus();
}

int oslGetSaveLoadType() {
	return saveLoadType;
}

int oslSaveLoadGetResult() {
	return savedata.base.result;
}

void oslEndSaveLoadDialog() {
	if (oslSaveLoadIsBusy())
		return;
	saveLoadType = OSL_DIALOG_NONE;
	oslFreeSaveLoadData();
}
