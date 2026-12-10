// The firmware's message and error dialogs, answered by buttons the emulator presses
// (headless.args). Dialog k opens at 2 + 4k s of emulated time; the presses come 1.5 s
// (and 2 s) after. A yes/no dialog starts on No: X answers No, Left then X answers Yes,
// O backs out. A plain message and an error dialog have only Back, so O closes them.
#include <pspkernel.h>
#include <psputility.h>
#include <stdio.h>
#include <oslib/oslib.h>

PSP_MODULE_INFO("msgdialog", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static FILE *f;

static void check(const char *what, int ok) {
	fprintf(f, "%-48s %s\n", what, ok ? "PASS" : "FAIL");
	fflush(f);
}

static void waitUntil(int k) {
	while (sceKernelGetSystemTimeWide() < (2 + 4 * k) * 1000000LL)
		sceKernelDelayThread(10 * 1000);
}

// Opens dialog k (message, or error if message is NULL), draws it until it closes; returns the
// button pressed, or -1 if it wasn't set up or didn't close
static int ask(int k, const char *message, int yesno, int *result) {
	waitUntil(k);
	int r = message ? oslInitMessageDialog(message, yesno) : oslInitErrorDialog(0x80020001);
	if (r < 0 || oslGetDialogType() != (message ? OSL_DIALOG_MESSAGE : OSL_DIALOG_ERROR))
		return -1;
	if (oslDialogDrawAndWait(oslGetDialogType()) < 0)
		return -1;
	int pressed = oslGetDialogButtonPressed();
	*result = oslDialogGetResult();
	oslEndDialog();
	return oslGetDialogType() == OSL_DIALOG_NONE ? pressed : -1;
}

int main() {
	oslInit(0);
	oslInitGfx(OSL_PF_8888, 1);
	f = fopen("result.txt", "w");
	int result;
	check("yes/no, X -> No", ask(0, "X answers No", 1, &result) == PSP_UTILITY_MSGDIALOG_RESULT_NO);
	check("yes/no, Left then X -> Yes", ask(1, "Left then X answers Yes", 1, &result) == PSP_UTILITY_MSGDIALOG_RESULT_YES);
	check("yes/no, O -> Back", ask(2, "O backs out", 1, &result) == PSP_UTILITY_MSGDIALOG_RESULT_BACK);
	int pressed = ask(3, "A plain message: O closes it", 0, &result);
	fprintf(f, "plain message closed by O: button %d, result %d\n", pressed, result);
	check("plain message closes", pressed >= 0);
	pressed = ask(4, NULL, 0, &result);
	fprintf(f, "error dialog closed by O: button %d, result %d\n", pressed, result);
	check("error dialog closes", pressed >= 0);
	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
