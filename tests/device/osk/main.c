// The firmware's on-screen keyboard, driven by buttons the emulator presses (headless.args).
// Keyboard k opens at 2 + 4k s of emulated time on "abc"; the presses come 1.5 s and 2 s
// after. Start alone keeps the text, X types the selected key ("1") and O deletes the last
// character before Start. oslOskGetText and oslOskGetTextUCS2 return the same text.
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <oslib/oslib.h>

PSP_MODULE_INFO("osk", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static FILE *f;

// Opens keyboard k on "abc", draws it until it closes and checks the text it returns
static void type(int k, const char *what, const char *want) {
	while (sceKernelGetSystemTimeWide() < (2 + 4 * k) * 1000000LL)
		sceKernelDelayThread(10 * 1000);
	char text[64];
	unsigned short ucs2[64];
	memset(text, 0x55, sizeof(text));
	memset(ucs2, 0x55, sizeof(ucs2));
	oslInitOsk("osk test", "abc", 32, 1, 1);
	int ok = oslOskIsActive() && oslDialogDrawAndWait(OSL_DIALOG_OSK) >= 0;
	int result = oslOskGetResult();
	oslOskGetText(text);
	oslOskGetTextUCS2(ucs2);
	oslEndOsk();
	ok = ok && !oslOskIsActive() && strcmp(text, want) == 0;
	for (int i = 0; ok && i <= (int)strlen(want); i++)
		ok = ucs2[i] == (unsigned char)want[i];
	fprintf(f, "%-28s -> '%s', result %d %s\n", what, text, result, ok ? "PASS" : "FAIL");
	fflush(f);
}

int main() {
	oslInit(0);
	oslInitGfx(OSL_PF_8888, 1);
	f = fopen("result.txt", "w");
	type(0, "Start", "abc");
	type(1, "X, Start", "abc1");
	type(2, "O, Start", "ab");
	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
