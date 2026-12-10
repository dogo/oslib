// Device test for two PSPs: the one asked rejects the first connection request, which the asker
// sees as OSL_ADHOC_JOINED; it asks again and the second request is accepted.
#include "../adhoc.h"

PSP_MODULE_INFO("adhocreject", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static struct remotePsp *next_request(u32 ms) {
	struct remotePsp *req = NULL;
	for (u32 end = now_ms() + ms; !req && now_ms() < end; sceKernelDelayThread(50 * 1000))
		req = oslAdhocGetConnectionRequest();
	return req;
}

int main() {
	oslInit(0);
	int ret = oslAdhocInit("ULUS99999");
	struct remotePsp *req = NULL, *peer = NULL;
	int asker = ret == 0 && pair_up(&req, &peer);
	f = fopen(asker ? "result-B.txt" : "result-A.txt", "w");
	if (check("oslAdhocInit", ret == 0)) {
		if (asker) {
			check("first request rejected (JOINED)", oslAdhocRequestConnection(peer, 30, NULL) == OSL_ADHOC_JOINED);
			check("peer back to JOINED", peer->connectionState == OSL_ADHOC_JOINED);
			sceKernelDelayThread(1000 * 1000);
			ret = oslAdhocRequestConnection(peer, 30, NULL);
			check("second request accepted", ret == OSL_ADHOC_ACCEPTED || ret == OSL_ADHOC_ESTABLISHED);
			sceKernelDelayThread(2000 * 1000); // let the other side see it established before leaving
		} else if (check("first request", req != NULL)) {
			oslAdhocRejectConnection(req);
			check("rejected peer back to JOINED", req->connectionState == OSL_ADHOC_JOINED);
			struct remotePsp *again = next_request(30000);
			if (check("second request from the same PSP", again == req)) {
				oslAdhocAcceptConnection(again);
				u32 end = now_ms() + 10000;
				while (again->connectionState != OSL_ADHOC_ESTABLISHED && now_ms() < end)
					sceKernelDelayThread(50 * 1000);
				check("connection established", again->connectionState == OSL_ADHOC_ESTABLISHED);
				// oslAdhocRequestConnection looks once a second: let it see the connection before we leave
				sceKernelDelayThread(3000 * 1000);
			}
		}
	}
	finish();
	return 0;
}
