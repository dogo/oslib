// Device test: oslVfpu_sinf/cosf (radians) and oslSin/oslCos (degrees) run hand-encoded VFPU
// instructions; each must match libm times the distance over negative, fractional and large angles.
#include <pspkernel.h>
#include <stdio.h>
#include <math.h>
#include <oslib/oslib.h>

// Internal helpers (src/vfpu.h, not installed): the rotated image paths use them
extern float oslVfpu_sinf(float angle, float rayon);
extern float oslVfpu_cosf(float angle, float rayon);

PSP_MODULE_INFO("vfpu", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static FILE *f;

// worst error over n samples of fn against ref, relative to dist
static void sweep(const char *name, float (*fn)(float, float), double (*ref)(double), double scale,
                  float from, float to, float dist) {
	double worst = 0, at = 0;
	for (int i = 0; i <= 1000; i++) {
		float a = from + (to - from) * i / 1000;
		double err = fabs(fn(a, dist) - ref(a * scale) * dist) / fabs(dist);
		// A NaN compares false with anything: count it as the worst, and keep it
		if (isnan(err) || err > worst) {
			worst = err, at = a;
			if (isnan(err))
				break;
		}
	}
	// The VFPU's sin/cos are accurate to a few ulp near 1; 1e-5 catches a wrong register or opcode
	fprintf(f, "%-14s [%7.1f, %7.1f] x%-5g worst %.2e at %9.3f %s\n", name, from, to, dist, worst, at,
	        worst < 1e-5 ? "PASS" : "FAIL");
}

int main() {
	oslInit(0);
	f = fopen("result.txt", "w");
	sweep("oslVfpu_sinf", oslVfpu_sinf, sin, 1, -7, 7, 1);
	sweep("oslVfpu_cosf", oslVfpu_cosf, cos, 1, -7, 7, 1);
	sweep("oslVfpu_sinf", oslVfpu_sinf, sin, 1, -7, 7, -250);
	sweep("oslVfpu_cosf", oslVfpu_cosf, cos, 1, 0, 100, 1000);
	sweep("oslSin", oslSin, sin, M_PI / 180, -720, 720, 1);
	sweep("oslCos", oslCos, cos, M_PI / 180, -720, 720, 1);
	sweep("oslSin", oslSin, sin, M_PI / 180, 0, 1.5, 100);
	sweep("oslCos", oslCos, cos, M_PI / 180, 3600, 3700, 16384);
	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
