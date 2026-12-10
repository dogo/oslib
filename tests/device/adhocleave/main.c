// Device test for two PSPs: once connected, the one asked leaves (oslAdhocTerm). The other sees
// its peer become OSL_ADHOC_DISCONNECTED, the peer count drop to 0, and a new request fail at once.
#include "../adhoc.h"

PSP_MODULE_INFO("adhocleave", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

int main() {
	oslInit(0);
	int ret = oslAdhocInit("ULUS99999");
	struct remotePsp *req = NULL, *peer = NULL;
	int asker = ret == 0 && pair_up(&req, &peer);
	f = fopen(asker ? "result-B.txt" : "result-A.txt", "w");
	if (check("oslAdhocInit", ret == 0)) {
		if (asker) {
			ret = oslAdhocRequestConnection(peer, 30, NULL);
			if (check("connection accepted", ret == OSL_ADHOC_ACCEPTED || ret == OSL_ADHOC_ESTABLISHED)) {
				u32 end = now_ms() + 20000;
				while (peer->connectionState != OSL_ADHOC_DISCONNECTED && now_ms() < end)
					sceKernelDelayThread(50 * 1000);
				check("peer seen leaving (DISCONNECTED)", peer->connectionState == OSL_ADHOC_DISCONNECTED);
				check("peer count back to 0", oslAdhocGetRemotePspCount() == 0);
				check("no PSP at index 0", oslAdhocGetPspByIndex(0) == NULL);
				u32 start = now_ms();
				check("request to the gone PSP fails", oslAdhocRequestConnection(peer, 30, NULL) < 0);
				check("...at once", now_ms() - start < 1000);
			}
		} else if (check("connection request", req != NULL)) {
			oslAdhocAcceptConnection(req);
			u32 end = now_ms() + 10000;
			while (req->connectionState != OSL_ADHOC_ESTABLISHED && now_ms() < end)
				sceKernelDelayThread(50 * 1000);
			check("connection established, leaving", req->connectionState == OSL_ADHOC_ESTABLISHED);
			// oslAdhocRequestConnection looks once a second: let it see the connection before we leave
			sceKernelDelayThread(3000 * 1000);
		}
	}
	finish();
	return 0;
}
