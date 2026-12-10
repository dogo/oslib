// Device test for two PSPs (or two emulator instances): both run this. A PSP that sees the other
// and has the higher MAC address requests a connection (B); the one that gets the request accepts
// it (A), even if no hello of B's reached it first. B then sends "ping" until A answers "pong".
// Each writes result-A.txt or result-B.txt.
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <oslib/oslib.h>
#include <oslib/adhoc/pspadhoc.h>

PSP_MODULE_INFO("adhocpair", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static FILE *f;

static int check(const char *what, int ok) {
	fprintf(f, "%-36s %s\n", what, ok ? "PASS" : "FAIL");
	fflush(f);
	return ok;
}

static u32 now_ms(void) {
	return sceKernelGetSystemTimeLow() / 1000;
}

// Receive a datagram from peer into buf within ms; returns its length, or 0
static int receive(struct remotePsp *peer, char *buf, int size, u32 ms) {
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

static void acceptor(struct remotePsp *peer) {
	oslAdhocAcceptConnection(peer);

	char buf[32];
	int pings = 0;
	// Answer every ping until none comes for 3 s: B resends until a pong arrives
	while (receive(peer, buf, sizeof(buf), pings ? 3000 : 20000)) {
		if (strcmp(buf, "ping") == 0) {
			pings++;
			oslAdhocSendData(peer, "pong", 5);
		}
	}
	check("received ping, answered pong", pings > 0);
}

static void requester(struct remotePsp *peer) {
	int ret = oslAdhocRequestConnection(peer, 30, NULL);
	if (!check("connection request accepted", ret == OSL_ADHOC_ACCEPTED || ret == OSL_ADHOC_ESTABLISHED))
		return;

	char buf[32] = "";
	int got = 0;
	for (u32 end = now_ms() + 20000; !got && now_ms() < end;) {
		oslAdhocSendData(peer, "ping", 5);
		got = receive(peer, buf, sizeof(buf), 200) && strcmp(buf, "pong") == 0;
	}
	check("sent ping, received pong", got);
}

int main() {
	oslInit(0);
	int ret = oslAdhocInit("ULUS99999");
	u8 me[6];
	memcpy(me, oslAdhocGetMacAddress(), 6);

	// Wait for a request from the other PSP, or to see it and be the one to ask
	struct remotePsp *req = NULL, *peer = NULL;
	for (u32 end = now_ms() + 30000; ret == 0 && now_ms() < end; sceKernelDelayThread(50 * 1000)) {
		if ((req = oslAdhocGetConnectionRequest()) != NULL)
			break;
		peer = oslAdhocGetPspByIndex(0);
		if (peer && memcmp(me, peer->macAddress, 6) > 0)
			break;
	}
	int a = req != NULL || !(peer && memcmp(me, peer->macAddress, 6) > 0);

	f = fopen(a ? "result-A.txt" : "result-B.txt", "w");
	if (check("oslAdhocInit", ret == 0)) {
		if (a && check("connection request from the peer", req != NULL))
			acceptor(req);
		else if (!a && check("peer found", peer != NULL))
			requester(peer);
	}
	oslAdhocTerm();
	check("oslAdhocTerm", oslAdhocGetState() == ADHOC_UNINIT);
	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
