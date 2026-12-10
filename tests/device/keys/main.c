// Key reading with buttons the emulator presses at known emulated times (headless.args):
// oslWaitKey returns the key pressed (two at once packed, lower key first) when it is
// pressed; a button held 1 s reads once as pressed and once as released, or, with
// autorepeat on it, again after autoRepeatInit reads and then every autoRepeatInterval.
#include <pspkernel.h>
#include <stdio.h>
#include <oslib/oslib.h>

PSP_MODULE_INFO("keys", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static FILE *f;

static void check(const char *what, int ok) {
	fprintf(f, "%-52s %s\n", what, ok ? "PASS" : "FAIL");
	fflush(f);
}

static double now(void) {
	return sceKernelGetSystemTimeWide() / 1e6;
}

// Reads the keys once a frame until `until`; counts the reads where mask is held, pressed, released
static void hold(unsigned int mask, double until, int *held, int *pressed, int *released) {
	*held = *pressed = *released = 0;
	while (now() < until) {
		oslWaitVSync();
		OSL_CONTROLLER *k = oslReadKeys();
		*held += (k->held.value & mask) != 0;
		*pressed += (k->pressed.value & mask) != 0;
		*released += (k->released.value & mask) != 0;
	}
}

int main() {
	oslInit(0);
	f = fopen("result.txt", "w");

	oslFlushKey();
	int key = oslWaitKey(); // X at 1 s
	double t = now();
	check("oslWaitKey -> OSL_KEY_CROSS", key == OSL_KEY_CROSS);
	check("...when it is pressed (1 s)", t >= 1.0 && t < 1.1);

	key = oslWaitKey(); // X and O together at 2 s
	check("two keys at once -> CIRCLE | CROSS << 8", key == (OSL_KEY_CIRCLE | OSL_KEY_CROSS << 8));

	int held, pressed, released;
	hold(OSL_KEYMASK_LEFT, 4.5, &held, &pressed, &released); // Left from 3 s to 4 s
	fprintf(f, "Left held 1 s: %d reads held, %d pressed, %d released\n", held, pressed, released);
	check("held about 60 reads (1 s)", held >= 58 && held <= 62);
	check("pressed once, released once", pressed == 1 && released == 1);

	oslSetKeyAutorepeat(OSL_KEYMASK_RIGHT, 20, 10);
	hold(OSL_KEYMASK_RIGHT, 6.5, &held, &pressed, &released); // Right from 5 s to 6 s
	fprintf(f, "Right held 1 s, autorepeat 20/10: %d held, %d pressed, %d released\n", held, pressed, released);
	// the press, then reads 20, 30, ... while held
	int want = 1 + (held > 20 ? (held - 21) / 10 + 1 : 0);
	check("pressed again at reads 20, 30, ...", held >= 58 && pressed == want && released == 1);
	oslSetKeyAutorepeat(0, 0, 0);

	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
