// PSP adhoc functions.
// based on pspZorba's sample
// www.pspZorba.com
#include <pspkernel.h>
#include <pspsdk.h>
#include <pspwlan.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_adhoc.h>
#include <pspnet_adhocctl.h>
#include <pspnet_adhocmatching.h>
#include <psputility_netmodules.h>
#include <psputility_sysparam.h>
#include <string.h>

#include "pspadhoc.h"

static int state = ADHOC_UNINIT;
static u8 myMacAddress[8];
static struct productStruct product;
static int matchingHD = -1;
static int pdpHD = -1;
static int port = 0;

// Entries never move, so a remotePsp pointer keeps naming the same PSP; one that
// left stays in its slot as OSL_ADHOC_DISCONNECTED
static struct remotePsp allRemotePSP[MAX_REMOTEPSP];
static int allRemotePSPCount; // PSPs present
static int usedRemotePSPSlots; // slots filled since init, present or not

////////////////////////////////////////////////////////////////////////////////////////////////////////
// Internal functions:
////////////////////////////////////////////////////////////////////////////////////////////////////////
int _getMacAddress() {
	return sceWlanGetEtherAddr(myMacAddress);
}

#define ADHOC_MODULE_COUNT 2
#define OSL_NET_MODULE_ALREADY_LOADED ((int)0x80110802)

static const int adhocNetModules[ADHOC_MODULE_COUNT] = {
	PSP_NET_MODULE_COMMON,
	PSP_NET_MODULE_ADHOC,
};
static int adhocModulesLoaded[ADHOC_MODULE_COUNT] = { 0, 0 };

static void _unloadModules(void) {
	for (int i = ADHOC_MODULE_COUNT - 1; i >= 0; i--) {
		if (!adhocModulesLoaded[i]) continue;
		if (sceUtilityUnloadNetModule(adhocNetModules[i]) >= 0)
			adhocModulesLoaded[i] = 0;
	}
}

static int _loadModules(void) {
	for (int i = 0; i < ADHOC_MODULE_COUNT; i++) {
		if (adhocModulesLoaded[i]) continue;
		int ret = sceUtilityLoadNetModule(adhocNetModules[i]);
		if (ret == 0) {
			adhocModulesLoaded[i] = 1;
		} else if (ret != OSL_NET_MODULE_ALREADY_LOADED) {
			_unloadModules();
			return -1;
		}
	}
	return 0;
}

int _libNetInit() {
	return sceNetInit(0x20000, 0x20, 0x1000, 0x20, 0x1000);
	// return sceNetInit(128*1024, 42, 4*1024, 42, 4*1024);
}

int _libAdhocInit() {
	return sceNetAdhocInit();
}

int _libAdhocctlInit() {
	return sceNetAdhocctlInit(0x2000, 0x20, &product);
}

int _adhocctlConnect() {
	return sceNetAdhocctlConnect(NULL);
}

static int _adhocctlState(void) {
	for (int attempt = 0; attempt < 200; attempt++) {
		if (sceWlanDevIsPowerOn() != 1) return ADHOC_ERROR_WLAN;
		int s = 0;
		int ret = sceNetAdhocctlGetState(&s);
		if (ret < 0) return ret;
		if (s == 1) return 0;
		sceKernelDelayThread(50 * 1000);
	}
	return -1;
}

int _pdpCreate() {
	pdpHD = sceNetAdhocPdpCreate(myMacAddress, port, 0x400, 0);
	return pdpHD;
}

int _matchingInit() {
	return sceNetAdhocMatchingInit(0x20000);
}

void _matchingCB(int unk1, int event, unsigned char *macSource, int size, void *data);
int _createMatching() {
	matchingHD = sceNetAdhocMatchingCreate(3, 0xa, 0x22b, 0x800, 0x2dc6c0, 0x5b8d80, 3, 0x7a120, _matchingCB);
	return matchingHD;
}

int _startMatching() {
	char name[50] = "";
	sceUtilityGetSystemParamString(PSP_SYSTEMPARAM_ID_STRING_NICKNAME, name, 50);

	return sceNetAdhocMatchingStart(matchingHD, 0x10, 0x2000, 0x10, 0x2000, strlen(name), name);
}

// Peer table helpers require interrupts to be suspended by the caller.
static struct remotePsp *_findSlotByMacAddress(const u8 aMacAddress[6]) {
	if (aMacAddress == NULL) return NULL;
	int i = 0;
	for ( i = 0; i < usedRemotePSPSlots; i++) {
		if (memcmp(aMacAddress, allRemotePSP[i].macAddress, 6 * sizeof(u8)) == 0)
			return &allRemotePSP[i];
	}
	return NULL;
}

static struct remotePsp *_findByMacAddress(const u8 aMacAddress[6]) {
	struct remotePsp *pPsp = _findSlotByMacAddress(aMacAddress);
	return (pPsp != NULL && pPsp->connectionState != OSL_ADHOC_DISCONNECTED) ? pPsp : NULL;
}

static struct remotePsp *_findByState(int remotePspState) {
	int i = 0;
	for ( i = 0; i < usedRemotePSPSlots; i++) {
		if (allRemotePSP[i].connectionState == remotePspState)
			return &allRemotePSP[i];
	}
	return NULL;
}

static struct remotePsp *_newSlot(const u8 aMacAddress[6]) {
	int i = 0;
	struct remotePsp *pPsp = _findSlotByMacAddress(aMacAddress); // a PSP coming back gets its old slot
	if (pPsp != NULL) return pPsp;
	if (usedRemotePSPSlots < MAX_REMOTEPSP) return &allRemotePSP[usedRemotePSPSlots++];
	// shortcut: once every slot was filled a newcomer reuses a departed PSP's slot, so a pointer kept to that PSP names the newcomer; add a generation counter if that matters
	for ( i = 0; i < usedRemotePSPSlots; i++) {
		if (allRemotePSP[i].connectionState == OSL_ADHOC_DISCONNECTED)
			return &allRemotePSP[i];
	}
	return NULL;
}

void _matchingCB(int unk1, int event, unsigned char *macSource, int size, void *data) {
	if (macSource == NULL) return;
	unsigned int flags = sceKernelCpuSuspendIntr();
	struct remotePsp *pPsp = _findByMacAddress(macSource);

	// A PSP can ask to connect before any hello of its reached us: the request makes it known too
	if (pPsp == NULL && (event == MATCHING_JOINED || event == MATCHING_SELECTED) &&
	    (pPsp = _newSlot(macSource)) != NULL) {
		memset(pPsp, 0, sizeof(*pPsp));
		memcpy(pPsp->macAddress, macSource, 6 * sizeof(u8));
		pPsp->connectionState = OSL_ADHOC_JOINED;
		allRemotePSPCount++;
	}
	// A hello's data is the nickname, size bytes, not NUL-terminated. It also names a PSP whose request came first.
	if (pPsp != NULL && event == MATCHING_JOINED && pPsp->name[0] == '\0' && data != NULL && size > 0) {
		memset(pPsp->name, 0, sizeof(pPsp->name));
		memcpy(pPsp->name, data, size < (int)sizeof(pPsp->name) ? size : (int)sizeof(pPsp->name) - 1);
	}

	switch (event) {
	case MATCHING_JOINED: // A psp has joined
		break;
	case MATCHING_LEFT:
	case MATCHING_TIMEOUT:
	case MATCHING_DISCONNECT: // A psp has given up
		if (pPsp != NULL) {
			pPsp->connectionState = OSL_ADHOC_DISCONNECTED;
			if (allRemotePSPCount > 0) allRemotePSPCount--;
		}
		break;
	case MATCHING_SELECTED: // A PSP has selected me
		if (pPsp != NULL) {
			pPsp->connectionState = OSL_ADHOC_SELECTED;
		}
		break;
	case MATCHING_REJECTED:
		if (pPsp != NULL) {
			pPsp->connectionState = OSL_ADHOC_REJECTED;
		}
		break;
	case MATCHING_CANCELED:
		if (pPsp != NULL) {
			pPsp->connectionState = OSL_ADHOC_CANCELED;
		}
		break;
	case MATCHING_ESTABLISHED:
		if (pPsp != NULL) {
			pPsp->connectionState = OSL_ADHOC_ESTABLISHED;
		}
		break;
	case MATCHING_ACCEPTED:  // connection accepted
		if (pPsp != NULL) {
			pPsp->connectionState = OSL_ADHOC_ACCEPTED;
		}
		break;
	}
	sceKernelCpuResumeIntr(flags);
}

static void _resetPeers(void) {
	unsigned int flags = sceKernelCpuSuspendIntr();
	allRemotePSPCount = 0;
	usedRemotePSPSlots = 0;
	memset(allRemotePSP, 0, sizeof(allRemotePSP));
	sceKernelCpuResumeIntr(flags);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////
// Public functions:
////////////////////////////////////////////////////////////////////////////////////////////////////////
int oslAdhocInit(char *productID) {
	if (productID == NULL) return ADHOC_ERROR_CTL_INIT;
	if (state != ADHOC_UNINIT) return 0;

	memset(myMacAddress, 0, 8 * sizeof(u8));

	// product is a fixed 9-byte field (e.g. "ULUS99999"), not a NUL-terminated string
	memset(product.product, 0, sizeof(product.product));
	memcpy(product.product, productID, strnlen(productID, sizeof(product.product)));

	product.unknown = 0;
	_resetPeers();

	if (sceWlanDevIsPowerOn() != 1)
		return ADHOC_ERROR_WLAN;

	if (_getMacAddress() < 0)
		return ADHOC_ERROR_MAC;

	if (_loadModules() < 0) return ADHOC_ERROR_MODULES;

	// oslAdhocTerm() only runs once fully initialized, so undo a partial init here
	int ret;
	if (_libNetInit() < 0) {
		ret = ADHOC_ERROR_NET_INIT;
		goto unload_modules;
	}
	if (_libAdhocInit() < 0) {
		ret = ADHOC_ERROR_INIT;
		goto net_term;
	}

	if (_libAdhocctlInit() < 0) {
		ret = ADHOC_ERROR_CTL_INIT;
		goto adhoc_term;
	}

	if (_adhocctlConnect()) {
		ret = ADHOC_ERROR_CTL_CONNECT;
		goto ctl_term;
	}

	if (_adhocctlState() < 0) {
		ret = ADHOC_ERROR_CTL_CONNECT;
		goto ctl_disconnect;
	}

	port = 0x309;

	if (_pdpCreate() < 0) {
		ret = ADHOC_ERROR_PDP_CREATE;
		goto ctl_disconnect;
	}

	if (_matchingInit() < 0) {
		ret = ADHOC_ERROR_MATCHING_INIT;
		goto pdp_delete;
	}

	if (_createMatching() < 0) {
		ret = ADHOC_ERROR_MATCHING_CREATE;
		goto matching_term;
	}

	if (_startMatching() < 0) {
		ret = ADHOC_ERROR_MATCHING_START;
		goto matching_delete;
	}

	state = ADHOC_INIT;
	return 0;

matching_delete:
	sceNetAdhocMatchingDelete(matchingHD);
matching_term:
	sceNetAdhocMatchingTerm();
pdp_delete:
	sceNetAdhocPdpDelete(pdpHD, 0);
ctl_disconnect:
	sceNetAdhocctlDisconnect();
ctl_term:
	sceNetAdhocctlTerm();
adhoc_term:
	sceNetAdhocTerm();
net_term:
	sceNetTerm();
unload_modules:
	_unloadModules();
	_resetPeers();
	port = 0;
	matchingHD = -1;
	pdpHD = -1;
	return ret;
}

u8 *oslAdhocGetMacAddress() {
	return myMacAddress;
}

int oslAdhocGetRemotePspCount() {
	unsigned int flags = sceKernelCpuSuspendIntr();
	int count = allRemotePSPCount;
	sceKernelCpuResumeIntr(flags);
	return count;
}

struct remotePsp *oslAdhocGetPspByMacAddress(const u8 aMacAddress[6]) {
	unsigned int flags = sceKernelCpuSuspendIntr();
	struct remotePsp *peer = _findByMacAddress(aMacAddress);
	sceKernelCpuResumeIntr(flags);
	return peer;
}

struct remotePsp *oslAdhocFindRemotePspByMacAddress(const u8 aMacAddress[6]) {
	return oslAdhocGetPspByMacAddress(aMacAddress);
}

struct remotePsp *oslAdhocGetPspByIndex(int index) {
	if (index < 0) return NULL;

	struct remotePsp *peer = NULL;
	unsigned int flags = sceKernelCpuSuspendIntr();
	for (int i = 0; i < usedRemotePSPSlots; i++) {
		if (allRemotePSP[i].connectionState != OSL_ADHOC_DISCONNECTED && index-- == 0) {
			peer = &allRemotePSP[i];
			break;
		}
	}
	sceKernelCpuResumeIntr(flags);
	return peer;
}

int oslAdhocRequestConnection(struct remotePsp *aPsp, int timeOut, int (*requestConnectionCB)(int aPspState)) {
	if (aPsp == NULL || state != ADHOC_INIT) return -1;

	u8 targetMac[6];
	unsigned int flags = sceKernelCpuSuspendIntr();
	int connState = aPsp->connectionState;
	memcpy(targetMac, aPsp->macAddress, sizeof(targetMac));
	sceKernelCpuResumeIntr(flags);
	if (connState == OSL_ADHOC_DISCONNECTED) return -1;

	int ret = sceNetAdhocMatchingSelectTarget(matchingHD, targetMac, 0, 0);
	if (ret < 0) return ret;

	// The firmware's time_t is 32 bits: the high word of newlib's 64-bit one is never set
	u32 startTime = (u32)sceKernelLibcTime(NULL);

	for (;;) {
		flags = sceKernelCpuSuspendIntr();
		connState = aPsp->connectionState;
		int samePeer = memcmp(targetMac, aPsp->macAddress, sizeof(targetMac)) == 0;
		sceKernelCpuResumeIntr(flags);
		if (!samePeer || connState == OSL_ADHOC_DISCONNECTED) return -1;

		int quit = requestConnectionCB != NULL && requestConnectionCB(connState);

		flags = sceKernelCpuSuspendIntr();
		connState = aPsp->connectionState;
		samePeer = memcmp(targetMac, aPsp->macAddress, sizeof(targetMac)) == 0;
		int rejected = samePeer && connState == OSL_ADHOC_REJECTED;
		if (rejected) aPsp->connectionState = OSL_ADHOC_JOINED;
		sceKernelCpuResumeIntr(flags);

		if (!samePeer || connState == OSL_ADHOC_DISCONNECTED) return -1;
		if (rejected) return OSL_ADHOC_JOINED;
		if (connState == OSL_ADHOC_ACCEPTED || connState == OSL_ADHOC_ESTABLISHED)
			return connState;
		if (quit || (timeOut > 0 && (u32)sceKernelLibcTime(NULL) - startTime >= (u32)timeOut))
			break;
		sceKernelDelayThread(1000 * 1000);
	}
	return -1;
}

static void _copyPeerMac(const struct remotePsp *peer, u8 mac[6]) {
	unsigned int flags = sceKernelCpuSuspendIntr();
	memcpy(mac, peer->macAddress, 6);
	sceKernelCpuResumeIntr(flags);
}

int oslAdhocSendData(struct remotePsp *pPsp, void *data, int lenData) {
	if (state != ADHOC_INIT || pPsp == NULL || lenData < 0 || (lenData > 0 && data == NULL))
		return -1;

	u8 destMac[6];
	_copyPeerMac(pPsp, destMac);
	return sceNetAdhocPdpSend(pdpHD, destMac, port, data, (unsigned int)lenData, 0, 0);
}

int oslAdhocReceiveData(struct remotePsp *pPsp, void *data, int maxLen) {
	if (state != ADHOC_INIT || pPsp == NULL || data == NULL || maxLen <= 0)
		return -1;

	pdpStatStruct aStat;
	memset(&aStat, 0, sizeof(aStat));
	int sizeStat = sizeof(aStat);
	unsigned int sizeData = (unsigned int)maxLen;
	u8 sourceMac[8] = { 0 };
	u8 peerMac[6];
	_copyPeerMac(pPsp, peerMac);

	int ret = sceNetAdhocGetPdpStat(&sizeStat, &aStat);
	if (ret < 0) return ret;

	// rcvdData is everything queued; one recv returns one datagram, from any PSP
	if (aStat.rcvdData == 0) return 0;
	ret = sceNetAdhocPdpRecv(pdpHD, sourceMac, &aStat.port, data, &sizeData, 0, 1);
	if (ret < 0) return ret;
	if (sizeData > (unsigned int)maxLen) return -1;
	if (memcmp(sourceMac, peerMac, sizeof(peerMac)) != 0)
		return 0; // sent by another PSP: dropped
	return (int)sizeData;
}

struct remotePsp *oslAdhocGetConnectionRequest() {
	unsigned int flags = sceKernelCpuSuspendIntr();
	struct remotePsp *peer = _findByState(OSL_ADHOC_SELECTED);
	sceKernelCpuResumeIntr(flags);
	return peer;
}

void oslAdhocRejectConnection(struct remotePsp *aPsp) {
	if (aPsp == NULL || state != ADHOC_INIT) return;

	u8 targetMac[6];
	unsigned int flags = sceKernelCpuSuspendIntr();
	int connState = aPsp->connectionState;
	memcpy(targetMac, aPsp->macAddress, sizeof(targetMac));
	sceKernelCpuResumeIntr(flags);
	if (connState == OSL_ADHOC_DISCONNECTED) return;

	sceNetAdhocMatchingCancelTarget(matchingHD, targetMac);

	flags = sceKernelCpuSuspendIntr();
	if (aPsp->connectionState != OSL_ADHOC_DISCONNECTED &&
	    memcmp(targetMac, aPsp->macAddress, sizeof(targetMac)) == 0)
		aPsp->connectionState = OSL_ADHOC_JOINED;
	sceKernelCpuResumeIntr(flags);
}

void oslAdhocAcceptConnection(struct remotePsp *aPsp) {
	if (aPsp == NULL || state != ADHOC_INIT) return;

	u8 targetMac[6];
	unsigned int flags = sceKernelCpuSuspendIntr();
	int connState = aPsp->connectionState;
	memcpy(targetMac, aPsp->macAddress, sizeof(targetMac));
	sceKernelCpuResumeIntr(flags);
	if (connState == OSL_ADHOC_DISCONNECTED) return;

	sceNetAdhocMatchingSelectTarget(matchingHD, targetMac, 0, 0);
}

void oslAdhocTerm() {
	if (state != ADHOC_INIT) return;

	sceNetAdhocMatchingStop(matchingHD);
	sceNetAdhocMatchingDelete(matchingHD);
	sceNetAdhocMatchingTerm();
	sceNetAdhocPdpDelete(pdpHD, 0);
	sceNetAdhocctlDisconnect();
	sceNetAdhocctlTerm();
	sceNetAdhocTerm();
	sceNetTerm();
	_unloadModules();

	memset(myMacAddress, 0, 8 * sizeof(u8));
	matchingHD = -1;
	pdpHD = -1;
	port = 0;
	state = ADHOC_UNINIT;
	_resetPeers();
}

int oslAdhocGetState() {
	return state;
}
