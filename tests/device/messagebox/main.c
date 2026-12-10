// Device test for oslMessageBox, with buttons pressed by the emulator (headless.args: X at 1 s,
// square at 2.5 s, X at 4 s). It returns the option of the button pressed, leaves the drawing
// state and draw buffer as it found them, and a box without buttons closes with X.
#include <pspkernel.h>
#include <stdio.h>
#include <oslib/oslib.h>

PSP_MODULE_INFO("messagebox", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

extern int osl_isDrawingStarted;

static FILE *f;

static void check(const char *what, int ok) {
	fprintf(f, "%-44s %s\n", what, ok ? "PASS" : "FAIL");
	fflush(f);
}

int main() {
	oslInit(0);
	oslInitGfx(OSL_PF_8888, 1);
	f = fopen("result.txt", "w");

	int drawing = osl_isDrawingStarted;
	fprintf(f, "drawing before the first box: %d\n", drawing);
	unsigned int r = oslMessageBox("Press X for yes, O for no.", "First box",
	                               oslMake3Buttons(OSL_KEY_CROSS, OSL_MB_YES, OSL_KEY_CIRCLE, OSL_MB_NO, 0, 0));
	check("X -> OSL_MB_YES", r == OSL_MB_YES);
	check("drawing state after it as before", osl_isDrawingStarted == drawing);
	// The box stays on the displayed buffer
	oslWriteImageFilePNG(OSL_SECONDARY_BUFFER, "screen.png", 0);

	oslEndDrawing();
	oslStartDrawing();
	OSL_IMAGE *buf = oslGetDrawBuffer();
	r = oslMessageBox("Opened while drawing.", "Second box",
	                  oslMake3Buttons(OSL_KEY_TRIANGLE, OSL_MB_OK, OSL_KEY_SQUARE, OSL_MB_CANCEL, 0, 0));
	check("square -> OSL_MB_CANCEL", r == OSL_MB_CANCEL);
	check("still drawing after it, as before", osl_isDrawingStarted);
	check("draw buffer restored", oslGetDrawBuffer() == buf);
	oslEndDrawing();

	r = oslMessageBox("No buttons: X closes it.", "Third box", 0);
	check("box without buttons closed by X -> 0", r == 0);

	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
