// Device test for three PSPs. Each waits to see the two others, then takes a role by MAC address:
// A (lowest) accepts B's connection, B sends "ping" until A answers "pong", and C, connected to
// nobody, sends "noise" to A all along. oslAdhocReceiveData(A's peer B) must only return B's
// datagrams: C's are dropped.
#include "../adhoc.h"

PSP_MODULE_INFO("adhocfilter", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static int below(const u8 *a, const u8 *b) {
	return memcmp(a, b, 6) < 0;
}

int main() {
	oslInit(0);
	int ret = oslAdhocInit("ULUS99999");
	const u8 *me = oslAdhocGetMacAddress();
	struct remotePsp *p0 = NULL, *p1 = NULL;
	for (u32 end = now_ms() + 30000; ret == 0 && now_ms() < end && !p1; sceKernelDelayThread(50 * 1000)) {
		p0 = oslAdhocGetPspByIndex(0);
		p1 = oslAdhocGetPspByIndex(1);
	}
	// The others may see the last PSP a hello later than we did
	sceKernelDelayThread(4000 * 1000);
	if (p1 && below(p1->macAddress, p0->macAddress)) {
		struct remotePsp *t = p0;
		p0 = p1;
		p1 = t;
	}
	// rank among the three: 0 = A, 1 = B, 2 = C; p0 < p1 are the others
	int rank = !p1 ? -1 : below(me, p0->macAddress) ? 0 : below(me, p1->macAddress) ? 1 : 2;
	f = fopen(rank == 0 ? "result-A.txt" : rank == 1 ? "result-B.txt" : "result-C.txt", "w");
	if (check("oslAdhocInit", ret == 0) && check("both other PSPs seen", rank >= 0)) {
		char buf[32];
		if (rank == 0) { // A: p0 is B
			struct remotePsp *req = NULL;
			for (u32 end = now_ms() + 30000; !req && now_ms() < end; sceKernelDelayThread(50 * 1000))
				req = oslAdhocGetConnectionRequest();
			if (check("request from B", req == p0)) {
				oslAdhocAcceptConnection(req);
				int pings = 0, other = 0;
				while (receive(req, buf, sizeof(buf), pings ? 3000 : 20000)) {
					if (strcmp(buf, "ping") == 0) {
						pings++;
						oslAdhocSendData(req, "pong", 5);
					} else {
						other++;
					}
				}
				check("pings from B received", pings > 0);
				check("nothing else returned for B", other == 0);
			}
		} else if (rank == 1) { // B: p0 is A
			ret = oslAdhocRequestConnection(p0, 30, NULL);
			if (check("connection to A accepted", ret == OSL_ADHOC_ACCEPTED || ret == OSL_ADHOC_ESTABLISHED)) {
				int got = 0;
				for (u32 end = now_ms() + 20000; !got && now_ms() < end;) {
					oslAdhocSendData(p0, "ping", 5);
					got = receive(p0, buf, sizeof(buf), 200) && strcmp(buf, "pong") == 0;
				}
				check("pong from A", got);
			}
		} else { // C: p0 is A
			int sent = 0;
			for (u32 end = now_ms() + 8000; now_ms() < end; sceKernelDelayThread(20 * 1000))
				sent += oslAdhocSendData(p0, "noise", 6) >= 0;
			check("noise sent to A", sent > 0);
		}
	}
	finish();
	return 0;
}
