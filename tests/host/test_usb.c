#include "oslib.h"
#include "test.h"

#include <string.h>
#include "usb.h"

static int failModuleAt = -1;
static int failBusStart = 0;
static int failStorStart = 0;
static int failSetCapacity = 0;

static int nextModId = 100;
static int loadedCount = 0;
static SceUID loadedStack[16];
static int badStopUnloadCalls = 0;
static int stopCalls = 0;
static int unloadCalls = 0;
static int busRunning = 0;
static int storRunning = 0;
static int usbActivated = 0;
static int badDriverStops = 0;
static int devctlCalls = 0;

static void resetStubs(void) {
	failModuleAt = -1;
	failBusStart = 0;
	failStorStart = 0;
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

SceUID pspSdkLoadStartModule(const char *filename, int mpid) {
	(void)filename; (void)mpid;
	if (failModuleAt >= 0 && loadedCount == failModuleAt) {
		return -1;
	}
	SceUID id = nextModId++;
	if (loadedCount < 16)
		loadedStack[loadedCount++] = id;
	return id;
}

int sceKernelStopModule(SceUID modid, SceSize argsize, void *argp, int *status, void *option) {
	(void)argsize; (void)argp; (void)option;
	if (status) *status = 0;
	stopCalls++;
	if (loadedCount <= 0 || loadedStack[loadedCount - 1] != modid) {
		badStopUnloadCalls++;
		return -1;
	}
	return 0;
}

int sceKernelUnloadModule(SceUID modid) {
	unloadCalls++;
	if (loadedCount <= 0 || loadedStack[loadedCount - 1] != modid) {
		badStopUnloadCalls++;
		return -1;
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
		busRunning = 0;
		return 0;
	}
	if (strcmp(driverName, PSP_USBSTOR_DRIVERNAME) == 0) {
		if (!storRunning) badDriverStops++;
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
	failModuleAt = 3;
	CHECK_EQ(oslInitUsbStorage(), -1);
	CHECK_EQ(loadedCount, 0);
	CHECK_EQ(stopCalls, 3);
	CHECK_EQ(unloadCalls, 3);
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
	testFullLifecycleAndDoubleDeinit();
	return TEST_RESULT();
}
