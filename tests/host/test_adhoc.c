#include <pspkernel.h>
#include <pspsdk.h>
#include <pspwlan.h>
#include <pspnet.h>
#include <pspnet_adhoc.h>
#include <pspnet_adhocctl.h>
#include <pspnet_adhocmatching.h>
#include <psputility_netmodules.h>
#include <psputility_sysparam.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "pspadhoc.h"
#include "test.h"

// Fake network stack: the control link connects at once and every setup call
// succeeds, except the failStage-th one; opened counts what is left to tear down
static char sentProduct[sizeof(((struct productStruct *)0)->product)];
static int opened, setupCalls, failStage;

static pthread_mutex_t interrupts = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local int intrDepth;

unsigned int sceKernelCpuSuspendIntr(void) {
	if (intrDepth || pthread_mutex_lock(&interrupts) != 0) abort();
	intrDepth = 1;
	return 1;
}

void sceKernelCpuResumeIntr(unsigned int flags) {
	if (flags != 1 || intrDepth != 1) abort();
	intrDepth = 0;
	if (pthread_mutex_unlock(&interrupts) != 0) abort();
}

static void requireUnlocked(void) {
	if (intrDepth) abort();
}

enum {
	STOP_MATCHING = 1, DELETE_MATCHING, TERM_MATCHING, DELETE_PDP,
	DISCONNECT_CTL, TERM_CTL, TERM_ADHOC, TERM_NET,
	UNLOAD_MODULE = 200
};
#define TEST_NET_MODULE_ALREADY_LOADED ((int)0x80110802)
static int teardownLog[32], teardownCount;
static int loadCalls, failLoadModule, loadedModCount, failUnloadOnce;
static int preloadedModules[3]; // indexed by PSP_NET_MODULE_COMMON (1) / PSP_NET_MODULE_ADHOC (2)
static int recordedTeardown;
static int modules[3]; // 0 = absent, 1 = loaded
static int ctlResult, ctlState = 1, ctlPolls, wlanChecks, wlanOffAt;
static int unwrittenStat, oversizedRecv, pdpCalls, selectCalls, cancelCalls;
static void (*selectHook)(unsigned char *mac);
static void (*cancelHook)(unsigned char *mac);

static void recordTeardown(int event) {
	requireUnlocked();
	if (recordedTeardown) {
		if (teardownCount >= (int)(sizeof(teardownLog) / sizeof(teardownLog[0]))) abort();
		teardownLog[teardownCount++] = event;
	}
}

static int setup(int handle) {
	if (++setupCalls == failStage) return -1;
	opened++;
	return handle;
}

static int teardown(int event) {
	recordTeardown(event);
	opened--;
	return 0;
}

// Seconds; each 1 s wait advances it. The firmware's time_t is 32 bits, so like
// on the PSP only the low word is set and the high word holds whatever was there.
static unsigned int clockSeconds, delays, garbage = 0xDEAD0000;

int sceKernelDelayThread(unsigned int delay) {
	requireUnlocked();
	delays++;
	if (delay >= 1000 * 1000) clockSeconds += delay / (1000 * 1000);
	return 0;
}

time_t sceKernelLibcTime(time_t *t) {
	requireUnlocked();
	if (t) {
		((uint32_t *)t)[0] = clockSeconds;
		((uint32_t *)t)[1] = garbage++;
	}
	return (time_t)(((uint64_t)garbage++ << 32) | clockSeconds);
}

SceUID pspSdkLoadStartModule(const char *filename, int mpid) {
	(void)filename; (void)mpid;
	return 0;
}

int sceUtilityLoadNetModule(int module) {
	requireUnlocked();
	if (module != PSP_NET_MODULE_COMMON && module != PSP_NET_MODULE_ADHOC) abort();
	loadCalls++;
	if (module == failLoadModule) return -1;
	if (preloadedModules[module]) return TEST_NET_MODULE_ALREADY_LOADED;
	CHECK_EQ(modules[module], 0);
	modules[module] = 1;
	loadedModCount++;
	return 0;
}

int sceUtilityUnloadNetModule(int module) {
	if (module != PSP_NET_MODULE_COMMON && module != PSP_NET_MODULE_ADHOC) abort();
	if (modules[module] == 0) abort();
	recordTeardown(UNLOAD_MODULE + module);
	if (module == failUnloadOnce) {
		failUnloadOnce = 0;
		return -1;
	}
	modules[module] = 0;
	loadedModCount--;
	return 0;
}

int sceWlanDevIsPowerOn(void) {
	wlanChecks++;
	return wlanOffAt == 0 || wlanChecks < wlanOffAt;
}

int sceWlanGetEtherAddr(uint8_t *etherAddr) {
	memset(etherAddr, 0x11, 6);
	return 0;
}

int sceNetInit(int poolsize, int calloutprio, int calloutstack, int netintrprio, int netintrstack) {
	(void)poolsize; (void)calloutprio; (void)calloutstack; (void)netintrprio; (void)netintrstack;
	return setup(0);
}

int sceNetTerm(void) {
	return teardown(TERM_NET);
}

int sceNetAdhocInit(void) {
	return setup(0);
}

int sceNetAdhocTerm(void) {
	return teardown(TERM_ADHOC);
}

int sceNetAdhocPdpCreate(unsigned char *mac, unsigned short port, unsigned int bufsize, int unk1) {
	(void)mac; (void)port; (void)bufsize; (void)unk1;
	return setup(1);
}

int sceNetAdhocPdpDelete(int id, int unk1) {
	(void)id; (void)unk1;
	return teardown(DELETE_PDP);
}

int sceNetAdhocPdpSend(int id, unsigned char *destMacAddr, unsigned short port, void *data, unsigned int len, unsigned int timeout, int nonblock) {
	(void)id; (void)destMacAddr; (void)port; (void)data; (void)len; (void)timeout; (void)nonblock;
	requireUnlocked();
	pdpCalls++;
	return 0;
}

// Received datagrams, oldest first
#define MAX_QUEUED 4
static struct { u8 mac[6]; char data[16]; unsigned int len; } queued[MAX_QUEUED];
static int queuedCount;

static void queue(u8 macByte, const char *data) {
	memset(queued[queuedCount].mac, macByte, 6);
	queued[queuedCount].len = strlen(data);
	memcpy(queued[queuedCount].data, data, queued[queuedCount].len);
	queuedCount++;
}

int sceNetAdhocPdpRecv(int id, unsigned char *srcMacAddr, unsigned short *port, void *data, void *dataLength, unsigned int timeout, int nonblock) {
	unsigned int *len = dataLength;
	(void)id; (void)timeout; (void)nonblock;
	requireUnlocked();
	pdpCalls++;
	if (queuedCount == 0 || *len < queued[0].len) return -1;
	unsigned int capacity = *len;
	for (int i = 0; i < 8; i++) CHECK_EQ(srcMacAddr[i], 0);
	memcpy(srcMacAddr, queued[0].mac, 6);
	*port = 0x309;
	memcpy(data, queued[0].data, queued[0].len);
	*len = queued[0].len;
	memmove(&queued[0], &queued[1], --queuedCount * sizeof(queued[0]));
	if (oversizedRecv) *len = capacity + 1;
	return 0;
}

int sceNetAdhocGetPdpStat(int *size, pdpStatStruct *stat) {
	int i;
	(void)size;
	requireUnlocked();
	pdpCalls++;
	CHECK_EQ(*size, sizeof(*stat));
	CHECK(stat->next == NULL);
	CHECK_EQ(stat->port, 0);
	CHECK_EQ(stat->rcvdData, 0);
	if (unwrittenStat) return 0;
	for (i = 0; i < queuedCount; i++)
		stat->rcvdData += queued[i].len;
	return 0;
}

int sceNetAdhocctlInit(int stacksize, int priority, struct productStruct *product) {
	(void)stacksize; (void)priority;
	memcpy(sentProduct, product->product, sizeof(sentProduct));
	return setup(0);
}

int sceNetAdhocctlTerm(void) {
	return teardown(TERM_CTL);
}

int sceNetAdhocctlConnect(const char *name) {
	(void)name;
	return setup(0);
}

int sceNetAdhocctlDisconnect(void) {
	return teardown(DISCONNECT_CTL);
}

int sceNetAdhocctlGetState(int *event) {
	ctlPolls++;
	CHECK_EQ(*event, 0);
	if (ctlResult < 0) return ctlResult;
	*event = ctlState;
	return 0;
}

int sceNetAdhocMatchingInit(int memsize) {
	(void)memsize;
	return setup(0);
}

int sceNetAdhocMatchingTerm(void) {
	return teardown(TERM_MATCHING);
}

int sceNetAdhocMatchingCreate(int mode, int maxpeers, unsigned short port, int bufsize, unsigned int hellodelay, unsigned int pingdelay, int initcount, unsigned int msgdelay, pspAdhocMatchingCallback callback) {
	(void)mode; (void)maxpeers; (void)port; (void)bufsize; (void)hellodelay; (void)pingdelay; (void)initcount; (void)msgdelay; (void)callback;
	return setup(2);
}

int sceNetAdhocMatchingDelete(int matchingid) {
	(void)matchingid;
	return teardown(DELETE_MATCHING);
}

int sceNetAdhocMatchingStart(int matchingid, int evthpri, int evthstack, int inthpri, int inthstack, int optlen, void *optdata) {
	(void)matchingid; (void)evthpri; (void)evthstack; (void)inthpri; (void)inthstack; (void)optlen; (void)optdata;
	return setup(0);
}

int sceNetAdhocMatchingStop(int matchingid) {
	(void)matchingid;
	return teardown(STOP_MATCHING);
}

int sceNetAdhocMatchingSelectTarget(int matchingid, unsigned char *mac, int optlen, void *optdata) {
	(void)matchingid; (void)optlen; (void)optdata;
	requireUnlocked();
	selectCalls++;
	if (selectHook) selectHook(mac);
	return 0;
}

int sceNetAdhocMatchingCancelTarget(int matchingid, unsigned char *mac) {
	(void)matchingid;
	requireUnlocked();
	cancelCalls++;
	if (cancelHook) cancelHook(mac);
	return 0;
}

int sceUtilityGetSystemParamString(int id, char *str, int len) {
	(void)id;
	snprintf(str, len, "me");
	return 0;
}

// The product code is a fixed 9-byte field, not a C string: all 9 characters must reach the SDK
static void test_product_id_keeps_all_nine_characters(void) {
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	CHECK(memcmp(sentProduct, "ULUS99999", 9) == 0);
	oslAdhocTerm();
}

void _matchingCB(int unk1, int event, unsigned char *macSource, int size, void *data);
struct remotePsp *oslAdhocFindRemotePspByMacAddress(const u8 aMacAddress[6]);

// Heap copies sized exactly like the SDK's, so ASan flags any read past them
static void join(u8 macByte, const char *nick, int len) {
	unsigned char *mac = malloc(6);
	char *data = len ? malloc(len) : NULL;
	memset(mac, macByte, 6);
	if (len) memcpy(data, nick, len);
	_matchingCB(0, MATCHING_JOINED, mac, len, data);
	free(data);
	free(mac);
}

// The nickname arrives as optlen bytes without a NUL; the MAC is 6 bytes, not 8
static void test_join_reads_only_the_given_bytes(void) {
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	join(0xA1, "Alice", 5);
	join(0xB2, NULL, 0);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 2);
	CHECK(strcmp(oslAdhocGetPspByIndex(0)->name, "Alice") == 0);
	CHECK(strcmp(oslAdhocGetPspByIndex(1)->name, "") == 0);
	CHECK_EQ(oslAdhocGetPspByIndex(0)->macAddress[5], 0xA1);
	CHECK_EQ(oslAdhocGetPspByIndex(0)->connectionState, OSL_ADHOC_JOINED);
	oslAdhocTerm();
}

static void peerEvent(int event, u8 macByte) {
	unsigned char mac[6];
	memset(mac, macByte, 6);
	_matchingCB(0, event, mac, 0, NULL);
}

static void leave(u8 macByte) {
	peerEvent(MATCHING_DISCONNECT, macByte);
}

// A full list must neither take one PSP more nor read past its end when compacting
static void test_peer_list_stays_in_bounds(void) {
	int i;
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	for (i = 0; i <= MAX_REMOTEPSP; i++)
		join((u8)i, "x", 1);
	CHECK_EQ(oslAdhocGetRemotePspCount(), MAX_REMOTEPSP);

	leave(MAX_REMOTEPSP - 1);
	leave(0);
	CHECK_EQ(oslAdhocGetRemotePspCount(), MAX_REMOTEPSP - 2);
	CHECK_EQ(oslAdhocGetPspByIndex(0)->macAddress[0], 1);
	CHECK_EQ(oslAdhocGetPspByIndex(MAX_REMOTEPSP - 3)->macAddress[0], MAX_REMOTEPSP - 2);
	CHECK(oslAdhocGetPspByIndex(MAX_REMOTEPSP - 2) == NULL);
	oslAdhocTerm();
}

// A kept pointer names the same PSP while others come and go; one that left reads as disconnected
static void test_peer_pointers_stay_with_their_psp(void) {
	int i;
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	join(0xA1, "Alice", 5);
	join(0xB2, "Bob", 3);
	struct remotePsp *alice = oslAdhocGetPspByIndex(0);
	struct remotePsp *bob = oslAdhocGetPspByIndex(1);

	leave(0xA1);
	CHECK(strcmp(bob->name, "Bob") == 0);
	CHECK_EQ(alice->connectionState, OSL_ADHOC_DISCONNECTED);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 1);
	CHECK(oslAdhocGetPspByIndex(0) == bob);
	CHECK(oslAdhocGetPspByIndex(-1) == NULL);
	CHECK(oslAdhocGetPspByMacAddress(alice->macAddress) == NULL);

	join(0xC3, "Carol", 5);
	CHECK(strcmp(alice->name, "Alice") == 0);
	join(0xA1, "Alice", 5);
	CHECK(oslAdhocGetPspByMacAddress(alice->macAddress) == alice);
	CHECK_EQ(alice->connectionState, OSL_ADHOC_JOINED);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 3);

	// shortcut: with every slot taken, a newcomer reuses a departed PSP's slot
	for (i = 3; i < MAX_REMOTEPSP; i++)
		join((u8)i, "x", 1);
	leave(0xB2);
	join(0xD4, "Dave", 4);
	CHECK_EQ(oslAdhocGetRemotePspCount(), MAX_REMOTEPSP);
	CHECK(oslAdhocGetPspByMacAddress(bob->macAddress) == bob);
	CHECK(strcmp(bob->name, "Dave") == 0);
	oslAdhocTerm();
}

// One call returns one datagram from the given PSP, and never rewrites that PSP's MAC
static void test_receive_returns_one_datagram_from_the_peer(void) {
	char buffer[16] = "";
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	join(0xA1, "Alice", 5);
	struct remotePsp *alice = oslAdhocGetPspByIndex(0);

	queue(0xA1, "hi");
	queue(0xB2, "stranger");
	queue(0xA1, "again");
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, sizeof(buffer)), 2);
	CHECK(memcmp(buffer, "hi", 2) == 0);
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, sizeof(buffer)), 0);
	CHECK_EQ(alice->macAddress[0], 0xA1);
	CHECK(oslAdhocGetPspByMacAddress(alice->macAddress) == alice);
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, sizeof(buffer)), 5);
	CHECK(memcmp(buffer, "again", 5) == 0);
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, sizeof(buffer)), 0);
	oslAdhocTerm();
}

// The request waits out its timeout instead of giving up on the first check
static void test_request_waits_for_its_timeout(void) {
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	join(0xA1, "Alice", 5);
	delays = 0;
	CHECK_EQ(oslAdhocRequestConnection(oslAdhocGetPspByIndex(0), 3, NULL), -1);
	CHECK_EQ(delays, 3);
	oslAdhocTerm();
}

// Whichever setup step fails, init undoes the earlier ones so it can be retried
static void test_failed_init_is_torn_down(void) {
	int stage;
	for (stage = 1; stage <= 8; stage++) {
		setupCalls = 0;
		failStage = stage;
		CHECK(oslAdhocInit("ULUS99999") < 0);
		CHECK_EQ(oslAdhocGetState(), ADHOC_UNINIT);
		CHECK_EQ(opened, 0);
		CHECK_EQ(loadedModCount, 0);
	}
	failStage = 0;
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	CHECK_EQ(opened, 8);
	oslAdhocTerm();
	CHECK_EQ(opened, 0);
}

static void checkModuleTeardown(int offset, int count) {
	static const int order[2] = { PSP_NET_MODULE_COMMON, PSP_NET_MODULE_ADHOC };
	CHECK_EQ(teardownCount, offset + count);
	for (int i = count - 1; i >= 0; i--) {
		CHECK_EQ(teardownLog[offset++], UNLOAD_MODULE + order[i]);
	}
}

static void test_module_failures(void) {
	loadCalls = 0;
	CHECK_EQ(oslAdhocInit(NULL), ADHOC_ERROR_CTL_INIT);
	CHECK_EQ(loadCalls, 0);

	recordedTeardown = 1;
	loadCalls = teardownCount = 0;
	failLoadModule = PSP_NET_MODULE_COMMON;
	CHECK_EQ(oslAdhocInit("ULUS99999"), ADHOC_ERROR_MODULES);
	CHECK_EQ(loadCalls, 1);
	checkModuleTeardown(0, 0);
	CHECK_EQ(loadedModCount, 0);
	CHECK_EQ(opened, 0);
	CHECK_EQ(oslAdhocGetState(), ADHOC_UNINIT);

	loadCalls = teardownCount = 0;
	failLoadModule = PSP_NET_MODULE_ADHOC;
	CHECK_EQ(oslAdhocInit("ULUS99999"), ADHOC_ERROR_MODULES);
	CHECK_EQ(loadCalls, 2);
	checkModuleTeardown(0, 1);
	CHECK_EQ(loadedModCount, 0);
	CHECK_EQ(opened, 0);
	CHECK_EQ(oslAdhocGetState(), ADHOC_UNINIT);
	failLoadModule = 0;

	// Preloaded modules (e.g. loaded by caller) are accepted without taking ownership
	preloadedModules[PSP_NET_MODULE_COMMON] = 1;
	teardownCount = 0;
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	CHECK_EQ(loadedModCount, 1);
	CHECK_EQ(modules[PSP_NET_MODULE_COMMON], 0);
	CHECK_EQ(modules[PSP_NET_MODULE_ADHOC], 1);
	oslAdhocTerm();
	CHECK_EQ(loadedModCount, 0);
	CHECK_EQ(teardownCount, TERM_NET + 1);
	CHECK_EQ(teardownLog[TERM_NET], UNLOAD_MODULE + PSP_NET_MODULE_ADHOC);
	preloadedModules[PSP_NET_MODULE_COMMON] = 0;
	recordedTeardown = 0;

	// A module whose unload failed stays resident and is reused on the next init
	loadCalls = 0;
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	CHECK_EQ(loadCalls, 2);
	failUnloadOnce = PSP_NET_MODULE_ADHOC;
	oslAdhocTerm();
	CHECK_EQ(loadedModCount, 1);
	CHECK_EQ(modules[PSP_NET_MODULE_ADHOC], 1);
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	CHECK_EQ(loadedModCount, 2);
	CHECK_EQ(loadCalls, 3);
	oslAdhocTerm();
	CHECK_EQ(loadedModCount, 0);
}

static void test_ctl_poll_failures(void) {
	for (int mode = 0; mode < 3; mode++) {
		ctlResult = mode == 0 ? -12 : 0;
		wlanOffAt = mode == 1 ? 3 : 0;
		ctlState = 0;
		ctlPolls = wlanChecks = delays = 0;
		setupCalls = teardownCount = 0;
		recordedTeardown = 1;
		CHECK_EQ(oslAdhocInit("ULUS99999"), ADHOC_ERROR_CTL_CONNECT);
		CHECK_EQ(ctlPolls, mode == 2 ? 200 : 1);
		CHECK_EQ(delays, mode == 2 ? 200 : (unsigned int)mode);
		CHECK_EQ(setupCalls, 4);
		CHECK_EQ(teardownLog[0], DISCONNECT_CTL);
		CHECK_EQ(teardownLog[1], TERM_CTL);
		CHECK_EQ(teardownLog[2], TERM_ADHOC);
		CHECK_EQ(teardownLog[3], TERM_NET);
		checkModuleTeardown(4, 2);
		CHECK_EQ(opened, 0);
		CHECK_EQ(loadedModCount, 0);
		CHECK_EQ(oslAdhocGetState(), ADHOC_UNINIT);
	}
	recordedTeardown = 0;
	ctlState = 1;
}

static void test_pdp_guards(void) {
	struct remotePsp peer = { 0 };
	char buffer[16];
	pdpCalls = 0;
	CHECK_EQ(oslAdhocReceiveData(&peer, buffer, sizeof(buffer)), -1);
	CHECK_EQ(oslAdhocSendData(&peer, buffer, sizeof(buffer)), -1);
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	join(0xA1, NULL, 0);
	struct remotePsp *alice = oslAdhocGetPspByIndex(0);
	CHECK_EQ(oslAdhocReceiveData(NULL, buffer, sizeof(buffer)), -1);
	CHECK_EQ(oslAdhocReceiveData(alice, NULL, sizeof(buffer)), -1);
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, 0), -1);
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, -1), -1);
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, -100), -1);
	CHECK_EQ(oslAdhocSendData(NULL, buffer, sizeof(buffer)), -1);
	CHECK_EQ(oslAdhocSendData(alice, buffer, -1), -1);
	CHECK_EQ(oslAdhocSendData(alice, NULL, 1), -1);
	CHECK_EQ(pdpCalls, 0);
	CHECK_EQ(oslAdhocSendData(alice, NULL, 0), 0);
	CHECK_EQ(oslAdhocSendData(alice, buffer, sizeof(buffer)), 0);

	queue(0xA1, "hi");
	unwrittenStat = 1;
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, sizeof(buffer)), 0);
	CHECK_EQ(queuedCount, 1);
	unwrittenStat = 0;
	oversizedRecv = 1;
	CHECK_EQ(oslAdhocReceiveData(alice, buffer, sizeof(buffer)), -1);
	oversizedRecv = 0;
	CHECK_EQ(queuedCount, 0);
	oslAdhocTerm();
}

static int disconnectOnRejection(int peerState) {
	requireUnlocked();
	CHECK_EQ(peerState, OSL_ADHOC_REJECTED);
	leave(0xA1);
	return 0;
}

static void disconnectTarget(unsigned char *mac) {
	_matchingCB(0, MATCHING_DISCONNECT, mac, 0, NULL);
}

static void rejectTarget(unsigned char *mac) {
	_matchingCB(0, MATCHING_REJECTED, mac, 0, NULL);
}

static int quitRequest(int peerState) {
	(void)peerState;
	requireUnlocked();
	return 1;
}

static void test_connection_interleavings(void) {
	struct remotePsp peer = { 0 };
	selectCalls = cancelCalls = 0;
	CHECK_EQ(oslAdhocRequestConnection(&peer, 0, NULL), -1);
	oslAdhocAcceptConnection(&peer);
	oslAdhocRejectConnection(&peer);
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	CHECK_EQ(oslAdhocRequestConnection(NULL, 0, NULL), -1);
	oslAdhocAcceptConnection(NULL);
	oslAdhocRejectConnection(NULL);
	CHECK_EQ(selectCalls, 0);
	CHECK_EQ(cancelCalls, 0);
	_matchingCB(0, MATCHING_JOINED, NULL, 0, NULL);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 0);
	CHECK(oslAdhocGetPspByMacAddress(NULL) == NULL);
	CHECK(oslAdhocFindRemotePspByMacAddress(NULL) == NULL);
	CHECK(oslAdhocGetPspByIndex(-1) == NULL);

	join(0xA1, NULL, 0);
	struct remotePsp *alice = oslAdhocGetPspByIndex(0);
	selectHook = rejectTarget;
	CHECK_EQ(oslAdhocRequestConnection(alice, 0, disconnectOnRejection), -1);
	CHECK_EQ(alice->connectionState, OSL_ADHOC_DISCONNECTED);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 0);
	CHECK_EQ(oslAdhocRequestConnection(alice, 0, NULL), -1);
	CHECK_EQ(selectCalls, 1);
	join(0xA1, NULL, 0);
	CHECK_EQ(oslAdhocRequestConnection(alice, 0, NULL), OSL_ADHOC_JOINED);
	CHECK_EQ(alice->connectionState, OSL_ADHOC_JOINED);
	selectHook = NULL;
	delays = 0;
	CHECK_EQ(oslAdhocRequestConnection(alice, 0, quitRequest), -1);
	CHECK_EQ(delays, 0);
	peerEvent(MATCHING_ACCEPTED, 0xA1);
	CHECK_EQ(oslAdhocRequestConnection(alice, 0, NULL), OSL_ADHOC_ACCEPTED);
	peerEvent(MATCHING_ESTABLISHED, 0xA1);
	CHECK_EQ(oslAdhocRequestConnection(alice, 0, NULL), OSL_ADHOC_ESTABLISHED);

	peerEvent(MATCHING_SELECTED, 0xA1);
	CHECK(oslAdhocGetConnectionRequest() == alice);
	oslAdhocRejectConnection(alice);
	CHECK_EQ(alice->connectionState, OSL_ADHOC_JOINED);
	peerEvent(MATCHING_SELECTED, 0xA1);
	cancelHook = disconnectTarget;
	oslAdhocRejectConnection(alice);
	cancelHook = NULL;
	CHECK_EQ(alice->connectionState, OSL_ADHOC_DISCONNECTED);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 0);
	leave(0xA1);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 0);
	oslAdhocTerm();
}

// A PSP whose hello never reached us can still ask to connect: its request makes it known
static void test_request_from_unknown_psp(void) {
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	peerEvent(MATCHING_SELECTED, 0xB2);
	struct remotePsp *bob = oslAdhocGetConnectionRequest();
	CHECK(bob != NULL);
	CHECK_EQ(bob->macAddress[5], 0xB2);
	CHECK_EQ(bob->connectionState, OSL_ADHOC_SELECTED);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 1);
	CHECK(oslAdhocGetPspByIndex(0) == bob);
	join(0xB2, "Bob", 3); // its hello coming later keeps the request and brings the nickname
	CHECK(strcmp(bob->name, "Bob") == 0);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 1);
	CHECK_EQ(bob->connectionState, OSL_ADHOC_SELECTED);
	peerEvent(MATCHING_ACCEPTED, 0xC3); // other events from an unknown PSP still add nothing
	CHECK_EQ(oslAdhocGetRemotePspCount(), 1);
	oslAdhocTerm();
}

// Leaving or timing out disconnects the peer, and stacked departure events only count once
static void test_leave_and_timeout_disconnect_peer(void) {
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	join(0xA1, "Alice", 5);
	join(0xB2, "Bob", 3);
	struct remotePsp *alice = oslAdhocGetPspByIndex(0);
	struct remotePsp *bob = oslAdhocGetPspByIndex(1);

	peerEvent(MATCHING_ESTABLISHED, 0xA1);
	peerEvent(MATCHING_LEFT, 0xA1);
	CHECK_EQ(alice->connectionState, OSL_ADHOC_DISCONNECTED);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 1);
	CHECK(oslAdhocGetPspByMacAddress(alice->macAddress) == NULL);
	CHECK(oslAdhocGetPspByIndex(0) == bob);
	// A second departure event for the same PSP must not drop Bob from the count
	peerEvent(MATCHING_TIMEOUT, 0xA1);
	peerEvent(MATCHING_DISCONNECT, 0xA1);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 1);
	CHECK_EQ(bob->connectionState, OSL_ADHOC_JOINED);

	// Re-joining reuses Alice's slot, then timing out disconnects her again
	join(0xA1, "Alice", 5);
	CHECK(oslAdhocGetPspByMacAddress(alice->macAddress) == alice);
	CHECK_EQ(alice->connectionState, OSL_ADHOC_JOINED);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 2);

	peerEvent(MATCHING_ESTABLISHED, 0xB2);
	peerEvent(MATCHING_TIMEOUT, 0xB2);
	CHECK_EQ(bob->connectionState, OSL_ADHOC_DISCONNECTED);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 1);
	CHECK(oslAdhocGetPspByMacAddress(bob->macAddress) == NULL);

	// Unknown peers timing out or leaving are ignored
	peerEvent(MATCHING_LEFT, 0xC3);
	peerEvent(MATCHING_TIMEOUT, 0xC3);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 1);
	oslAdhocTerm();
}

static void test_term_order_and_reset(void) {
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	join(0xA1, NULL, 0);
	peerEvent(MATCHING_SELECTED, 0xA1);
	struct remotePsp *alice = oslAdhocGetConnectionRequest();
	CHECK(alice != NULL);
	u8 mac[6];
	memset(mac, 0xA1, sizeof(mac));

	teardownCount = 0;
	recordedTeardown = 1;
	oslAdhocTerm();
	for (int i = 0; i < TERM_NET; i++)
		CHECK_EQ(teardownLog[i], i + 1);
	checkModuleTeardown(TERM_NET, 2);
	CHECK_EQ(opened, 0);
	CHECK_EQ(loadedModCount, 0);
	CHECK_EQ(oslAdhocGetState(), ADHOC_UNINIT);
	CHECK_EQ(oslAdhocGetRemotePspCount(), 0);
	CHECK(oslAdhocGetPspByIndex(0) == NULL);
	CHECK(oslAdhocGetPspByMacAddress(mac) == NULL);
	CHECK(oslAdhocGetConnectionRequest() == NULL);
	CHECK_EQ(alice->macAddress[0], 0);
	oslAdhocTerm();
	checkModuleTeardown(TERM_NET, 2);
	recordedTeardown = 0;
}

#define STRESS_ITERATIONS 20000

static void *driveMatching(void *unused) {
	(void)unused;
	for (int i = 0; i < STRESS_ITERATIONS; i++) {
		u8 mac = (u8)(i % 4 + 1);
		peerEvent(MATCHING_JOINED, mac);
		peerEvent(MATCHING_SELECTED, mac);
		peerEvent(MATCHING_REJECTED, mac);
		_matchingCB(0, MATCHING_DISCONNECT, NULL, 0, NULL);
		if (i % 3 != 0) leave(mac);
	}
	return NULL;
}

static void test_concurrent_peer_access(void) {
	pthread_t worker;
	CHECK_EQ(oslAdhocInit("ULUS99999"), 0);
	join(1, NULL, 0);
	if (pthread_create(&worker, NULL, driveMatching, NULL) != 0) abort();

	for (int i = 0; i < STRESS_ITERATIONS; i++) {
		u8 mac[6];
		memset(mac, i % 4 + 1, sizeof(mac));
		int count = oslAdhocGetRemotePspCount();
		CHECK(count >= 0 && count <= 4);
		oslAdhocGetPspByMacAddress(mac);
		oslAdhocFindRemotePspByMacAddress(mac);
		oslAdhocRejectConnection(oslAdhocGetConnectionRequest());
		struct remotePsp *peer = oslAdhocGetPspByIndex(0);
		oslAdhocRequestConnection(peer, 1, quitRequest);
		oslAdhocRejectConnection(peer);
		oslAdhocAcceptConnection(peer);
		char buffer[8];
		oslAdhocSendData(peer, buffer, 0);
		oslAdhocReceiveData(peer, buffer, sizeof(buffer));
	}

	if (pthread_join(worker, NULL) != 0) abort();
	int reachable = 0;
	for (int i = 1; i <= 4; i++) {
		u8 mac[6];
		memset(mac, i, sizeof(mac));
		if (oslAdhocGetPspByMacAddress(mac) != NULL) reachable++;
	}
	CHECK_EQ(oslAdhocGetRemotePspCount(), reachable);
	CHECK(oslAdhocGetPspByIndex(reachable) == NULL);
	oslAdhocTerm();
}

int main(void) {
	test_product_id_keeps_all_nine_characters();
	test_join_reads_only_the_given_bytes();
	test_peer_list_stays_in_bounds();
	test_peer_pointers_stay_with_their_psp();
	test_receive_returns_one_datagram_from_the_peer();
	test_request_waits_for_its_timeout();
	test_failed_init_is_torn_down();
	test_module_failures();
	test_ctl_poll_failures();
	test_pdp_guards();
	test_connection_interleavings();
	test_request_from_unknown_psp();
	test_leave_and_timeout_disconnect_peer();
	test_term_order_and_reset();
	test_concurrent_peer_access();
	return TEST_RESULT();
}
