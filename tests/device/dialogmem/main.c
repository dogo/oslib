// Memory owned by the firmware dialogs: each save frees its copy of the data, a keyboard
// can be freed without being activated, and oslInitOsk's failures free only what they
// made. Heap measured with mallinfo. Writes and then removes
// ms0:/PSP/SAVEDATA/OSLTEST00MEMTEST (autosave shows no dialog).
#include <pspkernel.h>
#include <psputility.h>
#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <oslib/oslib.h>

PSP_MODULE_INFO("dialogmem", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define SAVEDIR "ms0:/PSP/SAVEDATA/OSLTEST00MEMTEST"

extern OSL_KEYBOARD *osl_osk;
extern SceUtilitySavedataParam savedata;
extern PspUtilitySavedataListSaveNewData newData;
extern pspUtilityNetconfData netConf;

static FILE *f;
static char data[64 * 1024];
static size_t failAllocationSize;
static int allocationFailures, savedataInitCalls, failSavedataInit;
static uintptr_t netconfWrapSp;

void *__real_malloc(size_t size);
int __real_sceUtilitySavedataInitStart(SceUtilitySavedataParam *params);
int __real_sceUtilityNetconfInitStart(pspUtilityNetconfData *data);

// Fail only the requested allocation; firmware allocations and cleanup stay real.
void *__wrap_malloc(size_t size) {
	if (failAllocationSize && size == failAllocationSize) {
		failAllocationSize = 0;
		allocationFailures++;
		return NULL;
	}
	return __real_malloc(size);
}

int __wrap_sceUtilitySavedataInitStart(SceUtilitySavedataParam *params) {
	savedataInitCalls++;
	if (failSavedataInit) return -1234;
	return __real_sceUtilitySavedataInitStart(params);
}

int __wrap_sceUtilityNetconfInitStart(pspUtilityNetconfData *params) {
	volatile int marker = 0;
	netconfWrapSp = (uintptr_t)&marker;
	(void)params;
	return -1;
}

static int heapUsed(void) {
	return mallinfo().uordblks;
}

static void saveData(struct oslSaveLoad *d, int mode) {
	memset(d, 0, sizeof(*d));
	strcpy(d->gameTitle, "OSLib test");
	strcpy(d->gameID, "OSLTEST00");
	strcpy(d->saveName, "MEMTEST");
	strcpy(d->savedataTitle, "dialogmem");
	strcpy(d->detail, "removed by the test");
	d->data = data;
	d->dataSize = sizeof(data);
	d->dialogType = mode;
}

// Runs one autosave to its end; returns its result, or -1 if it never ended.
static int autosave(int end) {
	struct oslSaveLoad d;
	saveData(&d, 2);
	oslInitSaveDialog(&d);
	for (int frame = 0; frame < 1200 && oslGetSaveLoadType() != OSL_DIALOG_NONE; frame++) {
		oslStartDrawing();
		oslDrawSaveLoad();
		oslEndDrawing();
		oslEndFrame();
		oslSyncFrame();
		if (oslGetLoadSaveStatus() == PSP_UTILITY_DIALOG_NONE) {
			int result = oslSaveLoadGetResult();
			if (end) oslEndSaveLoadDialog();
			return result;
		}
	}
	return -1;
}

static void saves(void) {
	fprintf(f, "5 autosaves of 64 KB       ");
	int result = autosave(1); // warm-up
	int before = heapUsed();
	for (int i = 0; i < 5 && result == 0; i++)
		result = autosave(1);
	int kept = heapUsed() - before;
	fprintf(f, "-> result %d, %d bytes kept %s\n", result, kept, !result && !kept ? "PASS" : "FAIL");
	sceIoRemove(SAVEDIR "/DATA.BIN");
	sceIoRemove(SAVEDIR "/PARAM.SFO");
	sceIoRmdir(SAVEDIR);
}

static void keyboardNeverActivated(void) {
	fprintf(f, "20 keyboards, not activated ");
	int before = heapUsed();
	for (int i = 0; i < 20; i++) {
		OSL_KEYBOARD *kbd = oslInitOskEx(1, -1);
		oslInitOskDataEx(kbd, 0, NULL, NULL, 64, 1);
		oslEndOskEx(kbd);
	}
	int kept = heapUsed() - before;
	fprintf(f, "-> %d bytes kept %s\n", kept, kept ? "FAIL" : "PASS");
}

static void initOskFails(void) {
	fprintf(f, "20 oslInitOsk, text alloc fails ");
	int before = heapUsed();
	for (int i = 0; i < 20; i++)
		oslInitOsk("desc", "text", 0x40000000, 1, -1); // (limit + 1) * 2 bytes can't be had
	int kept = heapUsed() - before;
	fprintf(f, "-> %d bytes kept, active %d %s\n", kept, osl_osk != NULL, !kept && !osl_osk ? "PASS" : "FAIL");
}

// Another keyboard is active: oslInitOsk must fail without touching it
static void initOskWhileAnotherActive(void) {
	fprintf(f, "oslInitOsk, another active ");
	OSL_KEYBOARD *other = oslInitOskEx(1, -1);
	osl_osk = other; // as if activated, without starting the firmware dialog
	oslInitOsk("desc", "text", 64, 1, -1);
	int kept = osl_osk == other;
	fprintf(f, "-> other still active %d %s\n", kept, kept ? "PASS" : "FAIL");
	if (kept) {
		osl_osk = NULL;
		oslEndOskEx(other);
	}
}

static void keyboardDataReinitialized(void) {
	fprintf(f, "20 keyboard data reinitializations ");
	int before = heapUsed();
	OSL_KEYBOARD *kbd = oslInitOskEx(1, -1);
	int ok = kbd != NULL;
	for (int i = 0; i < 20; i++)
		ok &= oslInitOskDataEx(kbd, 0, NULL, NULL, 64, 1);
	unsigned short *old = oslOskOutTextEx(kbd, 0);
	int failedBefore = allocationFailures;
	failAllocationSize = 65 * sizeof(unsigned short);
	ok &= !oslInitOskDataEx(kbd, 0, NULL, NULL, 64, 1);
	failAllocationSize = 0;
	int preserved = old && oslOskOutTextEx(kbd, 0) == old && allocationFailures == failedBefore + 1;
	oslEndOskEx(kbd);
	int kept = heapUsed() - before;
	fprintf(f, "-> old buffer preserved %d, %d bytes kept %s\n", preserved, kept, ok && preserved && !kept ? "PASS" : "FAIL");
}

static int saveRolledBack(int result) {
	return oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == result &&
	       !savedata.dataBuf && !savedata.dataBufSize && !savedata.dataSize;
}

static void saveFailures(void) {
	int allocationPassed = 0, initPassed = 0;
	for (int mode = 0; mode < 3; mode++) {
		struct oslSaveLoad d;
		saveData(&d, mode);
		int before = heapUsed();
		int callsBefore = savedataInitCalls;
		int failedBefore = allocationFailures;
		failAllocationSize = sizeof(data);
		oslInitSaveDialog(&d);
		failAllocationSize = 0;
		allocationPassed += saveRolledBack(-ENOMEM) && heapUsed() == before &&
		                    savedataInitCalls == callsBefore && allocationFailures == failedBefore + 1;
		oslEndSaveLoadDialog();

		before = heapUsed();
		callsBefore = savedataInitCalls;
		failSavedataInit = 1;
		oslInitSaveDialog(&d);
		failSavedataInit = 0;
		initPassed += saveRolledBack(-1234) && heapUsed() == before && savedataInitCalls == callsBefore + 1;
		oslEndSaveLoadDialog();
	}
	fprintf(f, "save malloc failure, 3 modes -> %d/3 rolled back %s\n", allocationPassed, allocationPassed == 3 ? "PASS" : "FAIL");
	fprintf(f, "save SDK init failure, 3 modes -> %d/3 rolled back %s\n", initPassed, initPassed == 3 ? "PASS" : "FAIL");
}

static void saveReplacements(void) {
	fprintf(f, "autosave replacement, no end ");
	int before = heapUsed();
	int result = autosave(0);
	if (!result) result = autosave(1);
	int kept = heapUsed() - before;
	fprintf(f, "-> result %d, %d bytes kept %s\n", result, kept, !result && !kept ? "PASS" : "FAIL");

	fprintf(f, "autosave then malloc failure ");
	before = heapUsed();
	result = autosave(0);
	int rolledBack = 0;
	if (!result) {
		struct oslSaveLoad d;
		saveData(&d, 2);
		int callsBefore = savedataInitCalls;
		int failedBefore = allocationFailures;
		failAllocationSize = sizeof(data);
		oslInitSaveDialog(&d);
		failAllocationSize = 0;
		rolledBack = saveRolledBack(-ENOMEM) && savedataInitCalls == callsBefore && allocationFailures == failedBefore + 1;
		oslEndSaveLoadDialog();
	}
	kept = heapUsed() - before;
	fprintf(f, "-> replacement rolled back %d, %d bytes kept %s\n", rolledBack, kept, rolledBack && !kept ? "PASS" : "FAIL");

	sceIoRemove(SAVEDIR "/DATA.BIN");
	sceIoRemove(SAVEDIR "/PARAM.SFO");
	sceIoRmdir(SAVEDIR);
}

static void netDialogAdhocStorage(void) {
	volatile int callerMarker = 0;
	uintptr_t callerSp = (uintptr_t)&callerMarker;
	netconfWrapSp = 0;
	oslInitNetDialog();
	uintptr_t ptr = (uintptr_t)netConf.adhocparam;
	uintptr_t lo = netconfWrapSp < callerSp ? netconfWrapSp : callerSp;
	uintptr_t hi = netconfWrapSp < callerSp ? callerSp : netconfWrapSp;
	int onStack = (ptr >= lo && ptr <= hi);
	fprintf(f, "net dialog adhocparam      -> non-stack %d %s\n",
	        ptr != 0 && !onStack, (ptr != 0 && !onStack) ? "PASS" : "FAIL");
}

static void saveNewDataTitleAndBounds(void) {
	struct oslSaveLoad d;
	saveData(&d, 0);
	memset(d.gameID, 'A', sizeof(d.gameID));
	memset(d.saveName, 'B', sizeof(d.saveName));
	failSavedataInit = 1;
	oslInitMultiSaveDialog(&d);
	failSavedataInit = 0;
	int titleOwned = (newData.title == savedata.sfoParam.title);
	int terminated = (savedata.gameName[sizeof(savedata.gameName) - 1] == '\0' &&
	                  savedata.saveName[sizeof(savedata.saveName) - 1] == '\0');
	oslEndSaveLoadDialog();
	fprintf(f, "save title & string bounds -> owned %d, nul %d %s\n",
	        titleOwned, terminated, (titleOwned && terminated) ? "PASS" : "FAIL");
}

static void loadDeleteInitFailures(void) {
	struct oslSaveLoad d;
	int initPassed = 0;
	saveData(&d, 0);
	failSavedataInit = 1;
	oslInitMultiLoadDialog(&d);
	initPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -1234);
	oslInitSingleLoadDialog(&d);
	initPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -1234);
	oslInitAutoLoadDialog(&d);
	initPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -1234);
	oslInitDeleteDialog(&d);
	initPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -1234);
	failSavedataInit = 0;
	fprintf(f, "load/delete SDK init fail  -> %d/4 rolled back %s\n",
	        initPassed, initPassed == 4 ? "PASS" : "FAIL");

	int invalidPassed = 0;
	int callsBefore = savedataInitCalls;
	saveData(&d, 2);
	d.dataSize = -1;
	oslInitSaveDialog(&d);
	invalidPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -EINVAL);
	saveData(&d, 2);
	d.data = NULL;
	d.dataSize = 64;
	oslInitSaveDialog(&d);
	invalidPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -EINVAL);
	saveData(&d, 2);
	d.dataSize = -1;
	oslInitLoadDialog(&d);
	invalidPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -EINVAL);
	oslInitSaveDialog(NULL);
	invalidPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -EINVAL);
	oslInitLoadDialog(NULL);
	invalidPassed += (oslGetSaveLoadType() == OSL_DIALOG_NONE && oslSaveLoadGetResult() == -EINVAL);
	int noCalls = (savedataInitCalls == callsBefore);
	fprintf(f, "saveload invalid args      -> %d/5 rejected, calls %d %s\n",
	        invalidPassed, savedataInitCalls - callsBefore,
	        (invalidPassed == 5 && noCalls) ? "PASS" : "FAIL");
}

static void saveBusyGuards(void) {
	struct oslSaveLoad d, other;
	saveData(&d, 2);
	saveData(&other, 0);
	strcpy(other.gameID, "OTHER0000");

	int before = heapUsed();
	oslInitSaveDialog(&d);
	int busy = (oslGetLoadSaveStatus() > PSP_UTILITY_DIALOG_NONE);
	void *origBuf = savedata.dataBuf;
	SceSize origSize = savedata.dataSize;
	int callsBefore = savedataInitCalls;
	int heapBusy = heapUsed();

	oslInitSaveDialog(&other);
	oslInitLoadDialog(&other);
	oslInitDeleteDialog(&other);
	oslEndSaveLoadDialog();

	int preserved = busy &&
	                oslGetSaveLoadType() == OSL_DIALOG_SAVE &&
	                savedata.dataBuf == origBuf &&
	                savedata.dataSize == origSize &&
	                strcmp(savedata.gameName, "OSLTEST00") == 0 &&
	                savedataInitCalls == callsBefore &&
	                heapUsed() == heapBusy;

	int result = -1;
	for (int frame = 0; frame < 1200 && oslGetLoadSaveStatus() != PSP_UTILITY_DIALOG_NONE; frame++) {
		oslStartDrawing();
		oslDrawSaveLoad();
		oslEndDrawing();
		oslEndFrame();
		oslSyncFrame();
	}
	if (oslGetLoadSaveStatus() == PSP_UTILITY_DIALOG_NONE) {
		result = oslSaveLoadGetResult();
		oslEndSaveLoadDialog();
	}
	int kept = heapUsed() - before;
	fprintf(f, "saveload busy guards       -> preserved %d, res %d, %d bytes kept %s\n",
	        preserved, result, kept, (preserved && result == 0 && kept == 0) ? "PASS" : "FAIL");

	sceIoRemove(SAVEDIR "/DATA.BIN");
	sceIoRemove(SAVEDIR "/PARAM.SFO");
	sceIoRmdir(SAVEDIR);
}

static void dialogDrawAndWaitCases(void) {
	struct oslSaveLoad d;

	// Case 1: OSL_PF_8888 with osl_alignBuffer = 0 (realSizeX would be 480 vs 512)
	saveData(&d, 2);
	oslInitSaveDialog(&d);
	int savedAlign = osl_alignBuffer;
	osl_alignBuffer = 0;
	int rAlign = oslDialogDrawAndWait(OSL_DIALOG_SAVELOAD);
	osl_alignBuffer = savedAlign;
	int resAlign = oslSaveLoadGetResult();
	oslEndSaveLoadDialog();
	fprintf(f, "drawAndWait align=0        -> ret %d, res %d %s\n",
	        rAlign, resAlign, (rAlign == 0 && resAlign == 0) ? "PASS" : "FAIL");

	// Case 2: OOM allocating background snapshot image
	saveData(&d, 2);
	oslInitSaveDialog(&d);
	int failedBefore = allocationFailures;
	failAllocationSize = sizeof(OSL_IMAGE);
	int rOom = oslDialogDrawAndWait(OSL_DIALOG_SAVELOAD);
	failAllocationSize = 0;
	int resOom = oslSaveLoadGetResult();
	oslEndSaveLoadDialog();
	fprintf(f, "drawAndWait OOM            -> ret %d, res %d %s\n",
	        rOom, resOom, (rOom == 0 && resOom == 0 && allocationFailures == failedBefore + 1) ? "PASS" : "FAIL");

	// Case 3: Non-8888 display buffer (OSL_PF_5650)
	oslEndDrawing();
	oslInitGfx(OSL_PF_5650, 1);
	oslEndDrawing();
	saveData(&d, 2);
	oslInitSaveDialog(&d);
	int r5650 = oslDialogDrawAndWait(OSL_DIALOG_SAVELOAD);
	int res5650 = oslSaveLoadGetResult();
	oslEndSaveLoadDialog();
	fprintf(f, "drawAndWait 5650           -> ret %d, res %d %s\n",
	        r5650, res5650, (r5650 == 0 && res5650 == 0) ? "PASS" : "FAIL");

	// Case 4: Invalid dialogType returns error immediately
	int rInvalid = oslDialogDrawAndWait(99);
	fprintf(f, "drawAndWait invalid type   -> ret %d %s\n",
	        rInvalid, rInvalid < 0 ? "PASS" : "FAIL");

	sceIoRemove(SAVEDIR "/DATA.BIN");
	sceIoRemove(SAVEDIR "/PARAM.SFO");
	sceIoRmdir(SAVEDIR);
}

int main() {
	oslInit(0);
	oslInitGfx(OSL_PF_8888, 1);
	f = fopen("result.txt", "w");
	if (!f) {
		perror("result.txt");
		oslEndGfx();
		sceKernelExitGame();
		return 1;
	}
	setvbuf(f, NULL, _IONBF, 0); // keep what was written if a case crashes
	for (unsigned i = 0; i < sizeof(data); i++) data[i] = i;

	saves();
	keyboardNeverActivated();
	initOskFails();
	initOskWhileAnotherActive();
	keyboardDataReinitialized();
	saveFailures();
	saveReplacements();
	netDialogAdhocStorage();
	saveNewDataTitleAndBounds();
	loadDeleteInitFailures();
	saveBusyGuards();
	dialogDrawAndWaitCases();

	fprintf(f, "DONE\n");
	fclose(f);
	oslEndGfx();
	sceKernelExitGame();
	return 0;
}
