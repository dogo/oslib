// Helpers shared by the ad hoc device tests that run on several PSPs at once.
#ifndef ADHOC_TEST_H
#define ADHOC_TEST_H

#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <oslib/oslib.h>
#include <oslib/adhoc/pspadhoc.h>

static FILE *f;

static inline int check(const char *what, int ok) {
	fprintf(f, "%-40s %s\n", what, ok ? "PASS" : "FAIL");
	fflush(f);
	return ok;
}

static inline u32 now_ms(void) {
	return sceKernelGetSystemTimeLow() / 1000;
}

// Receive a datagram from peer into buf within ms; returns its length, or 0
static inline int receive(struct remotePsp *peer, char *buf, int size, u32 ms) {
	u32 end = now_ms() + ms;
	while (now_ms() < end) {
		int n = oslAdhocReceiveData(peer, buf, size - 1);
		if (n > 0) {
			buf[n] = '\0';
			return n;
		}
		sceKernelDelayThread(10 * 1000);
	}
	return 0;
}

// Wait for a connection request (returned in *req), or to see a PSP with a lower MAC address than
// ours, which we then ask (returned in *peer). Returns 1 if we are the one asking.
static inline int pair_up(struct remotePsp **req, struct remotePsp **peer) {
	const u8 *me = oslAdhocGetMacAddress();
	*req = *peer = NULL;
	for (u32 end = now_ms() + 30000; now_ms() < end; sceKernelDelayThread(50 * 1000)) {
		if ((*req = oslAdhocGetConnectionRequest()) != NULL)
			return 0;
		*peer = oslAdhocGetPspByIndex(0);
		if (*peer && memcmp(me, (*peer)->macAddress, 6) > 0)
			return 1;
	}
	return 0;
}

static inline void finish(void) {
	oslAdhocTerm();
	check("oslAdhocTerm", oslAdhocGetState() == ADHOC_UNINIT);
	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
}

#endif
