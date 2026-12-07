#include "oslib.h"
#include <assert.h>

int osl_quit, osl_isDrawingStarted, osl_ditheringEnabled;
OSL_IMAGE osl_secondaryBufferImage;
OSL_IMAGE *osl_curBuf;
OSL_FONT *osl_curFont, *osl_sceFont;
OSL_FONTINFO osl_sceFontInfo;

static OSL_IMAGE previousBuffer;
static OSL_FONT previousFont, dialogFont;
static unsigned int padButtons;
static u32 remoteButtons;
static unsigned int buttonsAfterWait;
static int waits, starts, ends, quitCalls;
static int quitOnWait, checkDrawingBeforeWait;

int sceCtrlSetSamplingCycle(int cycle) {
	return 0;
}

int sceCtrlSetSamplingMode(int mode) {
	return 0;
}

int sceCtrlPeekBufferPositive(SceCtrlData *data, int count) {
	*data = (SceCtrlData) { .Buttons = padButtons, .Lx = 128, .Ly = 128 };
	return 1;
}

int scePowerTick(int type) {
	return 0;
}

int sceHprmIsRemoteExist(void) {
	return 1;
}

int sceHprmPeekCurrentKey(u32 *keys) {
	*keys = remoteButtons;
	return 0;
}

int sceDisplayWaitVblankStart(void) {
	if (checkDrawingBeforeWait) {
		assert(!osl_isDrawingStarted && ends == 1);
		assert(oslGetDrawBuffer() == &previousBuffer);
	}
	assert(++waits == 1);
	padButtons = buttonsAfterWait;
	osl_quit = quitOnWait;
	return 0;
}

void oslWaitVSync(void) {
	sceDisplayWaitVblankStart();
}

void oslQuit(void) {
	assert(oslGetDrawBuffer() == &previousBuffer);
	assert(!osl_isDrawingStarted);
	quitCalls++;
	osl_quit = 1;
}

void oslStartDrawing(void) {
	if (!osl_isDrawingStarted) {
		starts++;
		osl_isDrawingStarted = 1;
	}
}

void oslEndDrawing(void) {
	assert(osl_isDrawingStarted);
	ends++;
	osl_isDrawingStarted = 0;
}

void oslSetDrawBuffer(OSL_IMAGE *img) {
	assert(osl_isDrawingStarted && img);
	osl_curBuf = img;
}

void oslSetDithering(int enabled) {
	osl_ditheringEnabled = enabled;
}

void oslSetScreenClipping(int x0, int y0, int x1, int y1) {
	assert(osl_isDrawingStarted);
}

void oslDrawGradientRect(int x0, int y0, int x1, int y1, OSL_COLOR c0, OSL_COLOR c1, OSL_COLOR c2, OSL_COLOR c3) {
	assert(osl_isDrawingStarted && oslGetDrawBuffer() == OSL_SECONDARY_BUFFER);
}

void oslDrawRect(int x0, int y0, int x1, int y1, OSL_COLOR color) {
	assert(osl_isDrawingStarted);
}

void oslDrawLine(int x0, int y0, int x1, int y1, OSL_COLOR color) {
	assert(osl_isDrawingStarted);
}

void oslDrawString(int x, int y, const char *str) {
	assert(osl_isDrawingStarted && str);
}

void oslDrawTextBox(int x0, int y0, int x1, int y1, const char *str, int format) {
	assert(osl_isDrawingStarted && str);
}

void oslSetBkColor(OSL_COLOR color) {
}

void oslSetTextColor(OSL_COLOR color) {
}

OSL_FONT *oslLoadFont(OSL_FONTINFO *info) {
	return &dialogFont;
}

static void testBitfields(void) {
	OSL_KEYLIST pad;
	OSL_REMOTEKEYLIST remote;
	assert(sizeof(pad) == 4 && sizeof(remote) == 4);

#define CHECK_KEY(keys, field, mask) do { \
		(keys).value = (mask); \
		assert((keys).field == 1); \
		(keys).value = ~(unsigned int)(mask); \
		assert((keys).field == 0); \
} while (0)
	CHECK_KEY(pad, select, OSL_KEYMASK_SELECT);
	CHECK_KEY(pad, start, OSL_KEYMASK_START);
	CHECK_KEY(pad, up, OSL_KEYMASK_UP);
	CHECK_KEY(pad, right, OSL_KEYMASK_RIGHT);
	CHECK_KEY(pad, down, OSL_KEYMASK_DOWN);
	CHECK_KEY(pad, left, OSL_KEYMASK_LEFT);
	CHECK_KEY(pad, L, OSL_KEYMASK_L);
	CHECK_KEY(pad, R, OSL_KEYMASK_R);
	CHECK_KEY(pad, triangle, OSL_KEYMASK_TRIANGLE);
	CHECK_KEY(pad, circle, OSL_KEYMASK_CIRCLE);
	CHECK_KEY(pad, cross, OSL_KEYMASK_CROSS);
	CHECK_KEY(pad, square, OSL_KEYMASK_SQUARE);
	CHECK_KEY(pad, home, OSL_KEYMASK_HOME);
	CHECK_KEY(pad, hold, OSL_KEYMASK_HOLD);
	CHECK_KEY(pad, note, OSL_KEYMASK_NOTE);
	CHECK_KEY(remote, rmplaypause, PSP_HPRM_PLAYPAUSE);
	CHECK_KEY(remote, rmforward, PSP_HPRM_FORWARD);
	CHECK_KEY(remote, rmback, PSP_HPRM_BACK);
	CHECK_KEY(remote, rmvolup, PSP_HPRM_VOL_UP);
	CHECK_KEY(remote, rmvoldown, PSP_HPRM_VOL_DOWN);
	CHECK_KEY(remote, rmhold, PSP_HPRM_HOLD);
#undef CHECK_KEY
}

static void testPreInit(void) {
	assert(osl_keys == &osl_pad && osl_remotekeys == &osl_remote);
	oslSetKeyAutorepeatMask(OSL_KEYMASK_CROSS);

	osl_keys = NULL;
	oslSetHoldForAnalog(1);
	assert(osl_keys == &osl_pad && osl_keys->holdAffectsAnalog == 1);
	osl_keys = NULL;
	assert(oslReadKeys() == &osl_pad);
	osl_keys = NULL;
	assert(oslKbhit() == 0 && osl_keys == &osl_pad);
	osl_remotekeys = NULL;
	assert(oslReadRemoteKeys() == &osl_remote);
}

static void testKbhit(void) {
	static const struct {
		unsigned int buttons, packed;
	} cases[] = {
		{ 0, 0 },
		{ OSL_KEYMASK_NOTE, OSL_KEY_NOTE },
		{ OSL_KEYMASK_SELECT | OSL_KEYMASK_START | OSL_KEYMASK_UP | OSL_KEYMASK_RIGHT, 0x06050401 },
		{ OSL_KEYMASK_SELECT | OSL_KEYMASK_START | OSL_KEYMASK_UP | OSL_KEYMASK_RIGHT | OSL_KEYMASK_DOWN | OSL_KEYMASK_LEFT, 0x06050401 },
		{ 0x00ffffffu & ~PSP_CTRL_HOME, 0x04030201 }
	};
	for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		osl_pad = (OSL_CONTROLLER) { 0 };
		padButtons = cases[i].buttons;
		assert((unsigned int)oslKbhit() == cases[i].packed);
		assert(oslKbhit() == 0);
	}
}

static void checkRepeat(short init, short interval, unsigned int padMask, u32 remoteMask) {
	osl_pad = (OSL_CONTROLLER) { .autoRepeatInit = init, .autoRepeatInterval = interval, .autoRepeatMask = padMask };
	osl_remote = (OSL_REMOTECONTROLLER) { .autoRepeatInit = init, .autoRepeatInterval = interval, .autoRepeatMask = remoteMask };
	assert(oslReadKeys()->pressed.value == padButtons);
	assert(oslReadRemoteKeys()->pressed.value == remoteButtons);
	for (int tick = 1; tick <= 40000; tick++) {
		int repeat = interval > 0 && tick >= init && (tick - init) % interval == 0;
		assert(oslReadKeys()->pressed.value == (repeat ? padButtons & padMask : 0));
		assert(oslReadRemoteKeys()->pressed.value == (repeat ? remoteButtons & remoteMask : 0));
		// With this interval the counter should recycle well before the short limit.
		if (init != SHRT_MAX) {
			assert(osl_pad.autoRepeatCounter < 16 && osl_pad.autoRepeatCounter > -16);
			assert(osl_remote.autoRepeatCounter < 16 && osl_remote.autoRepeatCounter > -16);
		}
	}
}

static void testAutoRepeat(void) {
	padButtons = OSL_KEYMASK_CROSS;
	remoteButtons = PSP_HPRM_PLAYPAUSE;
	checkRepeat(10, 4, padButtons, remoteButtons);
	checkRepeat(0, 4, padButtons, remoteButtons);
	checkRepeat(-5, 4, padButtons, remoteButtons);
	checkRepeat(SHRT_MIN, 4, padButtons, remoteButtons);
	checkRepeat(SHRT_MAX, 4, padButtons, remoteButtons);
	checkRepeat(3, 10, padButtons, remoteButtons);
	checkRepeat(0, 0, padButtons, remoteButtons);
	checkRepeat(10, 4, OSL_KEYMASK_CIRCLE, PSP_HPRM_FORWARD);
	padButtons = remoteButtons = 0;
	checkRepeat(10, 4, OSL_KEYMASK_CROSS, PSP_HPRM_PLAYPAUSE);
}

static void checkMessage(const char *text, const char *title, unsigned int flags, unsigned int expected,
                         int alreadyDrawing, int alreadyQuitting, int quitDuringWait, unsigned int initialButtons,
                         int expectedWaits, int expectedQuitCalls) {
	osl_pad = (OSL_CONTROLLER) { 0 };
	osl_curBuf = &previousBuffer;
	osl_curFont = &previousFont;
	osl_ditheringEnabled = 0;
	osl_isDrawingStarted = alreadyDrawing;
	osl_quit = alreadyQuitting;
	waits = starts = ends = quitCalls = 0;
	quitOnWait = quitDuringWait;
	padButtons = initialButtons;
	buttonsAfterWait = OSL_KEYMASK_CROSS;
	assert(oslMessageBox(text, title, flags) == expected);
	assert(oslGetDrawBuffer() == &previousBuffer);
	assert(osl_curFont == &previousFont && osl_ditheringEnabled == 0);
	assert(osl_quit == (alreadyQuitting || quitDuringWait || expectedQuitCalls));
	assert(osl_isDrawingStarted == (alreadyDrawing && !osl_quit));
	assert(ends == 1 && starts == (alreadyDrawing ? osl_isDrawingStarted : 1));
	assert(waits == expectedWaits && quitCalls == expectedQuitCalls);
}

static void testInvalidButton(void) {
	checkMessage("Text", "Title", oslMake3Buttons(0, OSL_MB_OK, 31, OSL_MB_YES, OSL_KEY_CROSS, OSL_MB_CANCEL),
	             OSL_MB_CANCEL, 0, 0, 0, OSL_KEYMASK_CROSS | (1u << 30), 0, 0);
}

static void testNullText(void) {
	checkMessage(NULL, "Title", 0, 0, 0, 0, 0, OSL_KEYMASK_CROSS, 0, 0);
	checkMessage("Text", NULL, 0, 0, 0, 0, 0, OSL_KEYMASK_CROSS, 0, 0);
}

static void testMessageCleanup(void) {
	osl_curBuf = NULL;
	assert(oslMessageBox(NULL, NULL, 0) == 0);
	assert(osl_curBuf == NULL && !osl_isDrawingStarted);

	checkDrawingBeforeWait = 1;
	checkMessage("Text", "Title", 0, 0, 1, 0, 0, 0, 1, 0);
	checkMessage("Text", "Title", 0, 0, 0, 1, 0, 0, 0, 0);
	checkMessage("Text", "Title", 0, 0, 1, 0, 1, 0, 1, 0);
	checkMessage("Text", "Title", oslMake3Buttons(OSL_KEY_CROSS, OSL_MB_QUIT, 0, 0, 0, 0), 0,
	             1, 0, 0, OSL_KEYMASK_CROSS, 0, 1);
}

int main(void) {
	testPreInit();
	testBitfields();
	testKbhit();
	testAutoRepeat();
	testInvalidButton();
	testNullText();
	testMessageCleanup();
	return 0;
}
