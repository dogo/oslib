#include "oslib.h"
#include "test.h"

#include <string.h>
#include "usb.h"

static int failLoadAt = -1;
static int failStartAt = -1;
static int failUnloadOnce = 0;
static int failBusStart = 0;
static int failStorStart = 0;
static int failBusStopOnce = 0;
static int failStorStopOnce = 0;
static int failSetCapacity = 0;

static int nextModId = 100;
static int loadedCount = 0;
static SceUID loadedStack[16];
static int startedStack[16];
static int badStopUnloadCalls = 0;
static int stopCalls = 0;
static int unloadCalls = 0;
static int busRunning = 0;
static int storRunning = 0;
static int usbActivated = 0;
static int badDriverStops = 0;
static int devctlCalls = 0;

static void resetStubs(void) {
	failLoadAt = -1;
	failStartAt = -1;
	failUnloadOnce = 0;
	failBusStart = 0;
	failStorStart = 0;
	failBusStopOnce = 0;
	failStorStopOnce = 0;
	failSetCapacity = 0;
	nextModId = 100;
	loadedCount = 0;
	badStopUnloadCalls = 0;
	stopCalls = 0;
	unloadCalls = 0;
	busRunning = 0;
	storRunning = 0;
	usbActivated = 0;
	badDriverStops = 0;
	devctlCalls = 0;
}

SceUID sceKernelLoadModule(const char *path, int flags, SceKernelLMOption *option) {
	(void)path; (void)flags; (void)option;
	if (failLoadAt >= 0 && loadedCount == failLoadAt) {
		return -1;
	}
	SceUID id = nextModId++;
	if (loadedCount < 16) {
		loadedStack[loadedCount] = id;
		startedStack[loadedCount] = 0;
		loadedCount++;
	}
	return id;
}

int sceKernelStartModule(SceUID modid, SceSize argsize, void *argp, int *status, void *option) {
	(void)argsize; (void)argp; (void)option;
	if (status) *status = 0;
	if (loadedCount <= 0 || loadedStack[loadedCount - 1] != modid) {
		badStopUnloadCalls++;
		return -1;
	}
	if (failStartAt >= 0 && (loadedCount - 1) == failStartAt) {
		return -1;
	}
	startedStack[loadedCount - 1] = 1;
	return 0;
}

SceUID pspSdkLoadStartModule(const char *filename, int mpid) {
	(void)mpid;
	SceUID id = sceKernelLoadModule(filename, 0, NULL);
	if (id < 0) return id;
	int status = 0;
	int res = sceKernelStartModule(id, 0, NULL, &status, NULL);
	if (res < 0) return res; // mirrors PSPSDK: leaves loaded module resident
	return id;
}

static int findLoaded(SceUID modid) {
	for (int i = 0; i < loadedCount; i++) {
		if (loadedStack[i] == modid)
			return i;
	}
	return -1;
}

int sceKernelStopModule(SceUID modid, SceSize argsize, void *argp, int *status, void *option) {
	(void)argsize; (void)argp; (void)option;
	if (status) *status = 0;
	stopCalls++;
	int idx = findLoaded(modid);
	if (idx < 0) {
		badStopUnloadCalls++;
		return -1;
	}
	startedStack[idx] = 0;
	return 0;
}

int sceKernelUnloadModule(SceUID modid) {
	unloadCalls++;
	int idx = findLoaded(modid);
	if (idx < 0) {
		badStopUnloadCalls++;
		return -1;
	}
	if (failUnloadOnce) {
		failUnloadOnce = 0;
		return -1;
	}
	for (int i = idx; i < loadedCount - 1; i++) {
		loadedStack[i] = loadedStack[i + 1];
		startedStack[i] = startedStack[i + 1];
	}
	loadedCount--;
	return 0;
}

int sceUsbStart(const char *driverName, int size, void *args) {
	(void)size; (void)args;
	if (strcmp(driverName, PSP_USBBUS_DRIVERNAME) == 0) {
		if (failBusStart) return -1;
		busRunning = 1;
		return 0;
	}
	if (strcmp(driverName, PSP_USBSTOR_DRIVERNAME) == 0) {
		if (failStorStart) return -1;
		storRunning = 1;
		return 0;
	}
	return -1;
}

int sceUsbStop(const char *driverName, int size, void *args) {
	(void)size; (void)args;
	if (strcmp(driverName, PSP_USBBUS_DRIVERNAME) == 0) {
		if (!busRunning) badDriverStops++;
		if (failBusStopOnce) {
			failBusStopOnce = 0;
			return -1;
		}
		busRunning = 0;
		return 0;
	}
	if (strcmp(driverName, PSP_USBSTOR_DRIVERNAME) == 0) {
		if (!storRunning) badDriverStops++;
		if (failStorStopOnce) {
			failStorStopOnce = 0;
			return -1;
		}
		storRunning = 0;
		return 0;
	}
	badDriverStops++;
	return -1;
}

int sceUsbstorBootSetCapacity(unsigned int size) {
	(void)size;
	return failSetCapacity ? -1 : 0;
}

int sceUsbActivate(unsigned int pid) {
	(void)pid;
	usbActivated = 1;
	return 0;
}

int sceUsbDeactivate(unsigned int pid) {
	(void)pid;
	usbActivated = 0;
	return 0;
}

int sceUsbGetState(void) {
	return usbActivated ? PSP_USB_ACTIVATED : 0;
}

int sceIoDevctl(const char *dev, unsigned int cmd, void *indata, int inlen, void *outdata, int outlen) {
	(void)dev; (void)cmd; (void)indata; (void)inlen; (void)outdata; (void)outlen;
	devctlCalls++;
	return 0;
}

static void testDeinitBeforeInit(void) {
	resetStubs();
	CHECK_EQ(oslDeinitUsbStorage(), 0);
	CHECK_EQ(stopCalls, 0);
	CHECK_EQ(unloadCalls, 0);
	CHECK_EQ(badStopUnloadCalls, 0);
	CHECK_EQ(badDriverStops, 0);
}

static void testPartialFailures(void) {
	resetStubs();
	failLoadAt = 3;
	CHECK_EQ(oslInitUsbStorage(), -1);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(stopCalls, 3);
	CHECK_EQ(unloadCalls, 3);
	CHECK_EQ(badStopUnloadCalls, 0);
	CHECK_EQ(badDriverStops, 0);

	// Load succeeds at index 3, but start fails: must unload module 3 as well as 2..0
	resetStubs();
	failStartAt = 3;
	CHECK_EQ(oslInitUsbStorage(), -1);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(unloadCalls, 4);
	CHECK_EQ(badStopUnloadCalls, 0);
	CHECK_EQ(badDriverStops, 0);

	resetStubs();
	failBusStart = 1;
	CHECK_EQ(oslInitUsbStorage(), -6);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(busRunning, 0);
	CHECK_EQ(badStopUnloadCalls, 0);
	CHECK_EQ(badDriverStops, 0);

	resetStubs();
	failStorStart = 1;
	CHECK_EQ(oslInitUsbStorage(), -7);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(busRunning, 0);
	CHECK_EQ(storRunning, 0);
	CHECK_EQ(badStopUnloadCalls, 0);
	CHECK_EQ(badDriverStops, 0);

	resetStubs();
	failSetCapacity = 1;
	CHECK_EQ(oslInitUsbStorage(), -8);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(busRunning, 0);
	CHECK_EQ(storRunning, 0);
	CHECK_EQ(badStopUnloadCalls, 0);
	CHECK_EQ(badDriverStops, 0);
}

static void testUnloadFailureRetainsId(void) {
	resetStubs();
	CHECK_EQ(oslInitUsbStorage(), 0);
	CHECK_EQ(loadedCount, 8);

	// First unload attempt fails on module 7: deinit must report error and retain ID
	failUnloadOnce = 1;
	CHECK(oslDeinitUsbStorage() < 0);
	CHECK_EQ(loadedCount, 1);

	// Re-init must not overwrite the retained ID; cleanup retries unload and succeeds
	CHECK_EQ(oslDeinitUsbStorage(), 0);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(badStopUnloadCalls, 0);

	// And if unload fails again during re-init cleanup, re-init fails without leaking
	CHECK_EQ(oslInitUsbStorage(), 0);
	failUnloadOnce = 1;
	CHECK(oslDeinitUsbStorage() < 0);
	CHECK_EQ(loadedCount, 1);
	failUnloadOnce = 1;
	CHECK_EQ(oslInitUsbStorage(), -1);
	CHECK_EQ(loadedCount, 1);
	CHECK_EQ(oslDeinitUsbStorage(), 0);
	CHECK_EQ(loadedCount, 0);
}

static void testDriverStopFailureRetainsState(void) {
	resetStubs();
	CHECK_EQ(oslInitUsbStorage(), 0);
	CHECK_EQ(busRunning, 1);
	CHECK_EQ(storRunning, 1);

	// Transient sceUsbStop failure during deinit: keep modules resident while driver runs
	failStorStopOnce = 1;
	CHECK(oslDeinitUsbStorage() < 0);
	CHECK_EQ(storRunning, 1);
	CHECK_EQ(busRunning, 0);
	CHECK_EQ(loadedCount, 8);

	// Retry deinit stops the still-running storage driver and then unloads modules
	CHECK_EQ(oslDeinitUsbStorage(), 0);
	CHECK_EQ(storRunning, 0);
	CHECK_EQ(busRunning, 0);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(badDriverStops, 0);

	// Transient sceUsbStop failure during init rollback (stor start fails, bus stop fails)
	resetStubs();
	failStorStart = 1;
	failBusStopOnce = 1;
	CHECK_EQ(oslInitUsbStorage(), -7);
	CHECK_EQ(busRunning, 1);
	CHECK_EQ(storRunning, 0);
	CHECK_EQ(loadedCount, 8);
	CHECK_EQ(oslDeinitUsbStorage(), 0);
	CHECK_EQ(busRunning, 0);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(badDriverStops, 0);

	// SetCapacity (-8) rollback where both driver stops fail:
	// modules stay resident, and subsequent init must not falsely report success
	resetStubs();
	failSetCapacity = 1;
	failStorStopOnce = 1;
	failBusStopOnce = 1;
	CHECK_EQ(oslInitUsbStorage(), -8);
	CHECK_EQ(busRunning, 1);
	CHECK_EQ(storRunning, 1);
	CHECK_EQ(loadedCount, 8);

	// If stop still fails on re-init teardown, init must fail instead of returning 0
	failSetCapacity = 0;
	failStorStopOnce = 1;
	CHECK_EQ(oslInitUsbStorage(), -1);
	CHECK_EQ(storRunning, 1);
	CHECK_EQ(loadedCount, 8);

	// Once stop succeeds, re-init tears down cleanly and completes full initialization
	CHECK_EQ(oslInitUsbStorage(), 0);
	CHECK_EQ(busRunning, 1);
	CHECK_EQ(storRunning, 1);
	CHECK_EQ(loadedCount, 8);
	CHECK_EQ(oslDeinitUsbStorage(), 0);
	CHECK_EQ(busRunning, 0);
	CHECK_EQ(storRunning, 0);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(badDriverStops, 0);
}

static void testFullLifecycleAndDoubleDeinit(void) {
	resetStubs();
	CHECK_EQ(oslInitUsbStorage(), 0);
	CHECK_EQ(loadedCount, 8);
	CHECK_EQ(busRunning, 1);
	CHECK_EQ(storRunning, 1);

	// Re-init while active must not double-load modules
	CHECK_EQ(oslInitUsbStorage(), 0);
	CHECK_EQ(loadedCount, 8);

	CHECK_EQ(oslStartUsbStorage(), 0);
	CHECK_EQ(usbActivated, 1);

	CHECK_EQ(oslDeinitUsbStorage(), 0);
	CHECK_EQ(usbActivated, 0);
	CHECK_EQ(devctlCalls, 1);
	CHECK_EQ(busRunning, 0);
	CHECK_EQ(storRunning, 0);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(stopCalls, 8);
	CHECK_EQ(unloadCalls, 8);
	CHECK_EQ(badStopUnloadCalls, 0);
	CHECK_EQ(badDriverStops, 0);

	// Second deinit must be a no-op
	CHECK_EQ(oslDeinitUsbStorage(), 0);
	CHECK_EQ(stopCalls, 8);
	CHECK_EQ(unloadCalls, 8);
	CHECK_EQ(badStopUnloadCalls, 0);
	CHECK_EQ(badDriverStops, 0);
}

int main(void) {
	testDeinitBeforeInit();
	testPartialFailures();
	testUnloadFailureRetainsId();
	testDriverStopFailureRetainsState();
	testFullLifecycleAndDoubleDeinit();
	return TEST_RESULT();
}
