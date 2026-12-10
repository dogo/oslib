// Device test: oslAdhocInit loads the ad hoc modules through sceUtilityLoadNetModule, joins a
// group alone and starts matching; oslAdhocTerm undoes it so a second init works too. Needs the
// WLAN switch on; no second PSP.
#include <pspkernel.h>
#include <stdio.h>
#include <oslib/oslib.h>
#include <oslib/adhoc/pspadhoc.h>

PSP_MODULE_INFO("adhocinit", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

int main() {
	oslInit(0);
	FILE *f = fopen("result.txt", "w");
	for (int run = 1; run <= 2; run++) {
		int ret = oslAdhocInit("ULUS99999");
		int st = oslAdhocGetState();
		fprintf(f, "run %d: init %d, state %d, peers %d %s\n", run, ret, st, oslAdhocGetRemotePspCount(),
		        ret == 0 && st == ADHOC_INIT ? "PASS" : "FAIL");
		fflush(f);
		oslAdhocTerm();
		fprintf(f, "run %d: term -> state %d %s\n", run, oslAdhocGetState(),
		        oslAdhocGetState() == ADHOC_UNINIT ? "PASS" : "FAIL");
		fflush(f);
		if (ret == ADHOC_ERROR_WLAN) break; // switch off: nothing more to learn
	}
	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
