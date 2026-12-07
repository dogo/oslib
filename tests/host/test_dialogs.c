#undef malloc
#undef free

#include "oslib.h"
#include "test.h"

#include <errno.h>
#include <psputility_htmlviewer.h>

extern unsigned short *intext, *desc;
extern pspUtilityMsgDialogParams dialog;
extern pspUtilityNetconfData netConf;

int osl_quit;
unsigned int *osl_list;
OSL_IMAGE osl_defaultBufferImage;

static size_t failSize;
static int allocationFailures, liveAllocations;

void *osl_test_malloc(size_t size) {
	if (failSize && size == failSize) {
		failSize = 0;
		allocationFailures++;
		return NULL;
	}
	void *ptr = malloc(size);
	if (ptr) {
		liveAllocations++;
		memset(ptr, 0xa5, size);
	}
	return ptr;
}

void osl_test_free(void *ptr) {
	if (ptr) liveAllocations--;
	free(ptr);
}

static int browserStatus, browserError, browserStarts;
static int createError, allocError, creates, allocations, frees, deletes;
static SceSize vplSize, allocatedSize;
static int vplExists;
static void *vplMemory;
static pspUtilityHtmlViewerParam *browserParams;

SceUID sceKernelCreateVpl(const char *name, int part, int attr, SceSize size, struct SceKernelVplOptParam *opt) {
	CHECK(!vplExists);
	creates++;
	vplSize = size;
	if (createError) return createError;
	vplExists = 1;
	return 0;
}

int sceKernelAllocateVpl(SceUID uid, SceSize size, void **data, unsigned int *timeout) {
	CHECK(vplExists && uid == 0 && !vplMemory);
	allocations++;
	allocatedSize = size;
	if (allocError) return allocError;
	vplMemory = malloc(1);
	CHECK(vplMemory != NULL);
	*data = vplMemory;
	return 0;
}

int sceKernelFreeVpl(SceUID uid, void *data) {
	CHECK(vplExists && uid == 0 && data && data == vplMemory);
	CHECK_EQ(browserStatus, PSP_UTILITY_DIALOG_NONE);
	frees++;
	free(vplMemory);
	vplMemory = NULL;
	return 0;
}

int sceKernelDeleteVpl(SceUID uid) {
	CHECK(vplExists && uid == 0 && !vplMemory);
	deletes++;
	vplExists = 0;
	return 0;
}

int sceUtilityHtmlViewerInitStart(pspUtilityHtmlViewerParam *params) {
	CHECK(params->memaddr && params->memaddr == vplMemory);
	browserStarts++;
	browserParams = params;
	if (!browserError) browserStatus = PSP_UTILITY_DIALOG_INIT;
	return browserError;
}

static int oskStatus, oskError, oskStarts;
static int messageStatus, messageError, messageStarts;
static int netStatus, netError, netStarts;
static int waits;
static void (*onVblank)(void);

int sceDisplayWaitVblankStart(void) {
	waits++;
	if (onVblank) onVblank();
	return 0;
}

int sceUtilityOskInitStart(SceUtilityOskParams *params) {
	CHECK_EQ(oskStatus, PSP_UTILITY_DIALOG_NONE);
	CHECK(&osl_osk->oskParams == params);
	oskStarts++;
	if (!oskError) oskStatus = PSP_UTILITY_DIALOG_INIT;
	return oskError;
}

int sceUtilityMsgDialogInitStart(pspUtilityMsgDialogParams *params) {
	CHECK(params == &dialog);
	messageStarts++;
	if (!messageError) messageStatus = PSP_UTILITY_DIALOG_INIT;
	return messageError;
}

int sceUtilityNetconfInitStart(pspUtilityNetconfData *params) {
	CHECK(params == &netConf && params->adhocparam);
	netStarts++;
	if (!netError) netStatus = PSP_UTILITY_DIALOG_INIT;
	return netError;
}

int sceUtilityGetSystemParamInt(int id, int *value) {
	CHECK(id == PSP_SYSTEMPARAM_ID_INT_LANGUAGE || id == PSP_SYSTEMPARAM_ID_INT_UNKNOWN);
	*value = id == PSP_SYSTEMPARAM_ID_INT_LANGUAGE ? 2 : 1;
	return 0;
}

int sceUtilityHtmlViewerGetStatus(void) {
	return browserStatus;
}

int sceUtilityOskGetStatus(void) {
	return oskStatus;
}

int sceUtilityMsgDialogGetStatus(void) {
	return messageStatus;
}

int sceUtilityNetconfGetStatus(void) {
	return netStatus;
}

int sceUtilityHtmlViewerShutdownStart(void) {
	return 0;
}

int sceUtilityOskShutdownStart(void) {
	return 0;
}

void sceUtilityMsgDialogShutdownStart(void) {
}

int sceUtilityNetconfShutdownStart(void) {
	return 0;
}

int sceUtilityHtmlViewerUpdate(int n) {
	return 0;
}

int sceUtilityOskUpdate(int n) {
	return 0;
}

void sceUtilityMsgDialogUpdate(int n) {
}

int sceUtilityNetconfUpdate(int n) {
	return 0;
}

int sceGuFinish(void) {
	return 0;
}

int sceGuSync(int mode, int what) {
	return 0;
}

void sceGuStart(int mode, void *list) {
}

void oslSetAlpha(u32 mode, u32 coeff) {
}

void oslStartDrawing(void) {
}

void oslEndDrawing(void) {
}

void oslCopyImageTo(OSL_IMAGE *dst, OSL_IMAGE *src) {
}

void oslClearScreen(int color) {
}

OSL_IMAGE *oslCreateImage(int x, int y, short location, short format) {
	return NULL;
}

void oslDeleteImage(OSL_IMAGE *img) {
}

void oslSyncDrawing(void) {
}

void oslDrawSaveLoad(void) {
}

int oslGetLoadSaveStatus(void) {
	return PSP_UTILITY_DIALOG_NONE;
}

int oslSyncFrameEx(int frameskip, int max_frameskip, int vsync) {
	return 0;
}

void oslEndFrame(void) {
}

static int startBrowser(int memory) {
	return oslBrowserInit("initial", "downloads", memory, 0, 0, 0, 0);
}

static void testBrowser(void) {
	oslEndBrowser();
	CHECK_EQ(frees, 0);
	CHECK_EQ(deletes, 0);

	browserStatus = PSP_UTILITY_DIALOG_VISIBLE;
	CHECK_EQ(startBrowser(64), OSL_BROWSER_ERROR_INIT);
	CHECK_EQ(creates, 0);
	browserStatus = PSP_UTILITY_DIALOG_NONE;
	CHECK_EQ(startBrowser(INT_MAX), OSL_BROWSER_ERROR_MEMORY);
	CHECK_EQ(startBrowser(INT_MAX - 255), OSL_BROWSER_ERROR_MEMORY);
	CHECK_EQ(creates, 0);

	createError = -100;
	CHECK_EQ(startBrowser(64), OSL_BROWSER_ERROR_MEMORY);
	CHECK_EQ(allocations, 0);
	CHECK_EQ(deletes, 0);
	createError = 0;

	allocError = -101;
	CHECK_EQ(startBrowser(64), OSL_BROWSER_ERROR_MEMORY);
	CHECK_EQ(deletes, 1);
	CHECK_EQ(frees, 0);
	CHECK_EQ(browserStarts, 0);
	CHECK(!vplExists);
	allocError = 0;

	browserError = -102;
	CHECK_EQ(startBrowser(64), -102);
	CHECK_EQ(deletes, 2);
	CHECK_EQ(frees, 1);
	CHECK(!vplExists && !oslBrowserIsActive());
	CHECK(browserParams && !browserParams->memaddr);
	browserError = 0;

	CHECK_EQ(startBrowser(0), 0);
	CHECK_EQ(allocatedSize, 10 * 1024 * 1024);
	CHECK_EQ(vplSize, allocatedSize + 256);
	CHECK_EQ(browserParams->base.language, 2);
	CHECK_EQ(browserParams->base.buttonSwap, 1);
	void *original = browserParams->memaddr;
	int before = creates;
	for (int status = PSP_UTILITY_DIALOG_INIT; status <= PSP_UTILITY_DIALOG_FINISHED; status++) {
		browserStatus = status;
		CHECK_EQ(oslBrowserInit("replacement", NULL, 64, 0, 0, 0, 0), OSL_BROWSER_ERROR_INIT);
		oslEndBrowser();
		CHECK(oslBrowserIsActive());
		CHECK_EQ(creates, before);
		CHECK_EQ(frees, 1);
		CHECK_EQ(deletes, 2);
		CHECK(browserParams->memaddr == original);
		CHECK(strcmp(browserParams->initialurl, "initial") == 0);
	}
	browserStatus = PSP_UTILITY_DIALOG_NONE;
	CHECK_EQ(startBrowser(64), OSL_BROWSER_ERROR_INIT);
	oslEndBrowser();
	oslEndBrowser();
	CHECK_EQ(frees, 2);
	CHECK_EQ(deletes, 3);
	CHECK(!vplExists && !oslBrowserIsActive() && !browserParams->memaddr);
	CHECK_EQ(startBrowser(INT_MAX - 256), 0);
	CHECK_EQ(vplSize, INT_MAX);
	browserStatus = PSP_UTILITY_DIALOG_NONE;
	oslEndBrowser();
}

static void quitOnVblank(void) {
	osl_quit = 1;
	// Bound the wait even if the function under test ignores osl_quit.
	if (waits > 1) {
		oskStatus = PSP_UTILITY_DIALOG_NONE;
		oslDeActivateOskEx(osl_osk);
	}
}

static void dismissOnVblank(void) {
	oskStatus = PSP_UTILITY_DIALOG_NONE;
	oslDeActivateOskEx(osl_osk);
}

static void testExtendedOsk(void) {
	CHECK(oslInitOskEx(INT_MAX, -1) == NULL);
	CHECK_EQ(oslActivateOskEx(NULL, 0), -1);
	CHECK_EQ(oslInitOskDataEx(NULL, 0, NULL, NULL, 0, 1), 0);

	OSL_KEYBOARD *first = oslInitOskEx(0, -1);
	OSL_KEYBOARD *second = oslInitOskEx(-1, 3);
	CHECK(first && second);
	if (!first || !second) {
		oslEndOskEx(first);
		oslEndOskEx(second);
		return;
	}
	CHECK_EQ(first->oskParams.datacount, 1);
	CHECK_EQ(first->oskParams.base.language, 2);
	CHECK_EQ(second->oskParams.datacount, 1);
	CHECK_EQ(second->oskParams.base.language, 3);
	CHECK_EQ(oslInitOskDataEx(first, -1, NULL, NULL, 0, 1), 0);
	CHECK_EQ(oslInitOskDataEx(first, 1, NULL, NULL, 0, 1), 0);
	const int invalidLimits[] = { INT_MIN, -1, INT_MAX };
	for (size_t i = 0; i < sizeof(invalidLimits) / sizeof(invalidLimits[0]); i++)
		CHECK_EQ(oslInitOskDataEx(first, 0, NULL, NULL, invalidLimits[i], 1), 0);

	CHECK_EQ(oslInitOskDataEx(first, 0, NULL, NULL, 0, 1), 1);
	CHECK_EQ(oslOskOutTextEx(first, 0)[0], 0);
	CHECK_EQ(oslInitOskDataEx(first, 0, NULL, NULL, 64, 1), 1);
	unsigned short *original = oslOskOutTextEx(first, 0);
	for (int i = 0; i <= 64; i++) CHECK_EQ(original[i], 0);
	original[0] = 'X';
	failSize = 65 * sizeof(unsigned short);
	int before = allocationFailures;
	CHECK_EQ(oslInitOskDataEx(first, 0, NULL, NULL, 64, 1), 0);
	CHECK_EQ(allocationFailures, before + 1);
	CHECK(oslOskOutTextEx(first, 0) == original);

	oskStatus = PSP_UTILITY_DIALOG_VISIBLE;
	CHECK_EQ(oslActivateOskEx(first, 0), -2);
	CHECK_EQ(oskStarts, 0);
	CHECK(!osl_osk);
	onVblank = dismissOnVblank;
	waits = 0;
	CHECK_EQ(oslActivateOskEx(first, 1), 0);
	CHECK_EQ(waits, 1);
	CHECK_EQ(oslActivateOskEx(first, 1), 0);
	CHECK_EQ(oskStarts, 1);
	CHECK_EQ(oslActivateOskEx(second, 0), -2);

	CHECK_EQ(oslInitOskDataEx(second, 0, NULL, NULL, 1, 1), 1);
	OSL_KEYBOARD *unused = oslInitOskEx(1, -1);
	CHECK(unused != NULL);
	oslEndOskEx(unused);
	for (int status = PSP_UTILITY_DIALOG_INIT; status <= PSP_UTILITY_DIALOG_FINISHED; status++) {
		oskStatus = status;
		CHECK_EQ(oslInitOskDataEx(first, 0, NULL, NULL, 8, 2), 0);
		CHECK(oslOskOutTextEx(first, 0) == original);
		CHECK_EQ(original[0], 'X');
		oslDeActivateOskEx(first);
		CHECK(oslOskIsActiveEx(first));
		oslEndOskEx(first);
		CHECK(oslOskIsActiveEx(first));
	}

	onVblank = quitOnVblank;
	waits = 0;
	CHECK_EQ(oslActivateOskEx(second, 1), -2);
	CHECK_EQ(waits, 1);
	CHECK(osl_osk == first);
	CHECK_EQ(oslActivateOskEx(second, 1), -2);
	CHECK_EQ(waits, 1);
	osl_quit = 0;
	onVblank = dismissOnVblank;
	waits = 0;
	CHECK_EQ(oslActivateOskEx(second, 1), 0);
	CHECK_EQ(waits, 1);
	oslEndOskEx(first);
	onVblank = NULL;
	oskStatus = PSP_UTILITY_DIALOG_NONE;
	oslEndOskEx(second);
	CHECK(!osl_osk);

	oskError = -103;
	OSL_KEYBOARD *failed = oslInitOskEx(1, -1);
	CHECK_EQ(oslActivateOskEx(failed, 0), -103);
	CHECK(!osl_osk);
	oskStatus = PSP_UTILITY_DIALOG_VISIBLE;
	oslEndOskEx(failed);
	oskStatus = PSP_UTILITY_DIALOG_NONE;
	oskError = 0;
}

static void checkEmptyText(void) {
	char narrow = 'X';
	unsigned short wide = 'X';
	oslOskGetText(&narrow);
	oslOskGetTextUCS2(&wide);
	CHECK_EQ(narrow, 0);
	CHECK_EQ(wide, 0);
}

static void testSimpleOsk(void) {
	oslOskGetText(NULL);
	oslOskGetTextUCS2(NULL);
	checkEmptyText();
	CHECK_EQ(oslOskGetResult(), 0);

	OSL_KEYBOARD fake = { 0 };
	SceUtilityOskData fakeData = { 0 };
	osl_osk = &fake;
	checkEmptyText(); // No data array.
	fake.oskParams.datacount = 1;
	checkEmptyText(); // Positive count with no data array.
	CHECK_EQ(oslInitOskDataEx(&fake, 0, NULL, NULL, 1, 1), 0);
	CHECK_EQ(oslOskGetResult(), 0);
	fake.oskParams.data = &fakeData;
	checkEmptyText(); // No output buffer.
	fake.oskParams.datacount = 0;
	checkEmptyText();
	fake.oskParams.datacount = -1;
	checkEmptyText();

	int before = oskStarts;
	oslInitOsk("replacement", "replacement", 4, 1, -1);
	CHECK(osl_osk == &fake && !intext && !desc);
	osl_osk = NULL;
	oskStatus = PSP_UTILITY_DIALOG_VISIBLE;
	oslInitOsk("external", "external", 4, 1, -1);
	CHECK_EQ(oskStarts, before);
	CHECK(!osl_osk && !intext && !desc);
	oskStatus = PSP_UTILITY_DIALOG_NONE;

	oslInitOsk(NULL, NULL, 4, 1, -1);
	CHECK(osl_osk && intext && desc);
	if (!osl_osk || !intext || !desc) return;
	CHECK_EQ(intext[0], 0);
	CHECK_EQ(desc[0], 0);
	checkEmptyText();
	oslOskGetText(NULL);
	oslOskGetTextUCS2(NULL);
	SceUtilityOskData *data = osl_osk->oskParams.data;
	osl_osk->oskParams.base.result = -200;
	const int results[] = { OSL_OSK_UNCHANGED, OSL_OSK_CANCEL, OSL_OSK_CHANGED };
	for (size_t i = 0; i < sizeof(results) / sizeof(results[0]); i++) {
		data->result = results[i];
		CHECK_EQ(oslOskGetResult(), results[i]);
	}
	CHECK_EQ(oslOskGetResultEx(osl_osk, -1), -200);

	const unsigned short nonAscii[] = { 0x0141, 0x0242, 0x0343, 0x0444, 0 };
	memcpy(data->outtext, nonAscii, sizeof(nonAscii));
	char narrow[5];
	unsigned short wide[5];
	oslOskGetText(narrow);
	oslOskGetTextUCS2(wide);
	CHECK(memcmp(narrow, "ABCD", sizeof(narrow)) == 0);
	CHECK(memcmp(wide, nonAscii, sizeof(wide)) == 0);

	data->outtext[1] = '\r';
	data->outtext[2] = '\n';
	oslOskGetText(narrow);
	oslOskGetTextUCS2(wide);
	CHECK(strcmp(narrow, "AD") == 0);
	CHECK_EQ(wide[0], nonAscii[0]);
	CHECK_EQ(wide[1], nonAscii[3]);
	CHECK_EQ(wide[2], 0);

	for (int status = PSP_UTILITY_DIALOG_INIT; status <= PSP_UTILITY_DIALOG_FINISHED; status++) {
		oskStatus = status;
		oslEndOsk();
		CHECK(osl_osk && intext == data->intext && desc == data->desc);
	}
	oskStatus = PSP_UTILITY_DIALOG_NONE;
	oslEndOsk();
	oslEndOsk();
	CHECK(!osl_osk && !intext && !desc);

	char high[] = { (char)0x80, (char)0xff, 0 };
	oslInitOsk(high, high, 4, 1, -1);
	CHECK(osl_osk && intext && desc);
	CHECK_EQ(intext[0], 0x80);
	CHECK_EQ(intext[1], 0xff);
	CHECK_EQ(desc[0], 0x80);
	CHECK_EQ(desc[1], 0xff);
	oskStatus = PSP_UTILITY_DIALOG_NONE;
	oslEndOskEx(osl_osk);
	before = oskStarts;
	oslInitOsk("replacement", "replacement", 4, 1, -1);
	CHECK_EQ(oskStarts, before);
	CHECK(!osl_osk && intext && desc);
	oslEndOsk();

	failSize = 5 * sizeof(unsigned short);
	before = allocationFailures;
	oslInitOsk("d", "i", 4, 1, -1);
	CHECK_EQ(allocationFailures, before + 1);
	CHECK(!osl_osk && !intext && !desc);
	oskError = -104;
	oslInitOsk("d", "i", 4, 1, -1);
	CHECK(!osl_osk && !intext && !desc);
	oskError = 0;
}

static void checkDialogsBusy(void) {
	unsigned char originalMessage[sizeof(dialog)], originalNet[sizeof(netConf)];
	memcpy(originalMessage, &dialog, sizeof(dialog));
	memcpy(originalNet, &netConf, sizeof(netConf));
	struct pspUtilityNetconfAdhoc *adhoc = netConf.adhocparam;
	unsigned int timeout = adhoc ? adhoc->timeout : 0;
	int type = oslGetDialogType();
	int beforeMessage = messageStarts, beforeNet = netStarts;
	CHECK_EQ(oslInitMessageDialog("replacement", 1), -EBUSY);
	CHECK_EQ(oslInitErrorDialog(42), -EBUSY);
	CHECK_EQ(oslInitNetDialog(), -EBUSY);
	CHECK_EQ(messageStarts, beforeMessage);
	CHECK_EQ(netStarts, beforeNet);
	CHECK_EQ(oslGetDialogType(), type);
	CHECK(memcmp(originalMessage, &dialog, sizeof(dialog)) == 0);
	CHECK(memcmp(originalNet, &netConf, sizeof(netConf)) == 0);
	if (adhoc) CHECK_EQ(adhoc->timeout, timeout);
}

static void testDialogs(void) {
	for (int status = PSP_UTILITY_DIALOG_INIT; status <= PSP_UTILITY_DIALOG_FINISHED; status++) {
		messageStatus = status;
		checkDialogsBusy();
		messageStatus = PSP_UTILITY_DIALOG_NONE;
		netStatus = status;
		checkDialogsBusy();
		netStatus = PSP_UTILITY_DIALOG_NONE;
	}
	CHECK_EQ(oslGetDialogType(), OSL_DIALOG_NONE);
	CHECK_EQ(oslInitMessageDialog(NULL, 0), 0);
	CHECK_EQ(dialog.message[0], 0);
	CHECK_EQ(dialog.options, PSP_UTILITY_MSGDIALOG_OPTION_TEXT);
	messageStatus = PSP_UTILITY_DIALOG_NONE;
	CHECK_EQ(oslInitMessageDialog("yes/no", 1), 0);
	CHECK(strcmp(dialog.message, "yes/no") == 0);
	CHECK_EQ(dialog.options, PSP_UTILITY_MSGDIALOG_OPTION_TEXT |
	         PSP_UTILITY_MSGDIALOG_OPTION_YESNO_BUTTONS | PSP_UTILITY_MSGDIALOG_OPTION_DEFAULT_NO);
	for (int status = PSP_UTILITY_DIALOG_INIT; status <= PSP_UTILITY_DIALOG_FINISHED; status++) {
		messageStatus = status;
		checkDialogsBusy();
		oslEndDialog();
		CHECK_EQ(oslGetDialogType(), OSL_DIALOG_MESSAGE);
	}

	messageStatus = PSP_UTILITY_DIALOG_NONE;
	CHECK_EQ(oslInitErrorDialog(123), 0);
	CHECK_EQ(dialog.mode, PSP_UTILITY_MSGDIALOG_MODE_ERROR);
	CHECK_EQ(dialog.errorValue, 123);
	checkDialogsBusy();
	oslEndDialog();
	CHECK_EQ(oslGetDialogType(), OSL_DIALOG_ERROR);

	messageStatus = PSP_UTILITY_DIALOG_NONE;
	CHECK_EQ(oslInitNetDialog(), 0);
	CHECK_EQ(netConf.action, PSP_NETCONF_ACTION_CONNECTAP);
	netConf.adhocparam->timeout = 42;
	checkDialogsBusy();
	oslEndDialog();
	CHECK_EQ(oslGetDialogType(), OSL_DIALOG_NETCONF);
	netStatus = PSP_UTILITY_DIALOG_NONE;
	netError = -105;
	CHECK_EQ(oslInitNetDialog(), -105);
	CHECK_EQ(oslGetDialogType(), OSL_DIALOG_NONE);
	netError = 0;

	CHECK_EQ(oslInitErrorDialog(123), 0);
	messageStatus = PSP_UTILITY_DIALOG_NONE;
	messageError = -106;
	CHECK_EQ(oslInitMessageDialog(NULL, 0), -106);
	CHECK_EQ(oslGetDialogType(), OSL_DIALOG_NONE);
	messageError = 0;
	CHECK_EQ(oslInitMessageDialog(NULL, 0), 0);
	messageStatus = PSP_UTILITY_DIALOG_NONE;
	oslEndDialog();
	oslEndDialog();
	CHECK_EQ(oslGetDialogType(), OSL_DIALOG_NONE);
}

int main(void) {
	testBrowser();
	testExtendedOsk();
	CHECK_EQ(liveAllocations, 0);
	testSimpleOsk();
	CHECK_EQ(liveAllocations, 0);
	testDialogs();
	return TEST_RESULT();
}
