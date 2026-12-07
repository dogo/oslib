#include <pspkernel.h>
#include <string.h>
#include "oslib.h"
#include "usb.h"

// Module IDs (-1 indicates not loaded) and driver/init state
static SceUID modules[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static int usbBusStarted = 0;
static int usbStorStarted = 0;
static int usbReady = 0;

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Private functions
///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Helper function to stop and unload a module, preserving its ID if unloading fails
static int oslStopUnloadModule(SceUID *modID) {
	if (*modID < 0)
		return 0;

	int status = 0;
	sceKernelStopModule(*modID, 0, NULL, &status, NULL);
	int res = sceKernelUnloadModule(*modID);
	if (res >= 0) {
		*modID = -1;
		return 0;
	}
	return res;
}

static int oslStopUsbDrivers(void) {
	int err = 0;
	if (usbStorStarted) {
		int res = sceUsbStop(PSP_USBSTOR_DRIVERNAME, 0, 0);
		if (res == 0) {
			usbStorStarted = 0;
		} else if (err == 0) {
			err = res;
		}
	}
	if (usbBusStarted) {
		int res = sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, 0);
		if (res == 0) {
			usbBusStarted = 0;
		} else if (err == 0) {
			err = res;
		}
	}
	return err;
}

static int oslUnloadUsbModules(void) {
	int err = 0;
	for (int i = 7; i >= 0; i--) {
		if (modules[i] >= 0) {
			int res = oslStopUnloadModule(&modules[i]);
			if (res < 0 && err == 0) {
				err = res;
			}
		}
	}
	return err;
}

static int oslUsbTeardown(void) {
	int err = oslStopUsbDrivers();
	if (err != 0)
		return err; // keep modules resident while a driver is still running
	return oslUnloadUsbModules();
}

static int oslLoadStartKernelModule(const char *path, SceUID *outModId) {
	SceKernelLMOption option;
	memset(&option, 0, sizeof(option));
	option.size = sizeof(option);
	option.mpidtext = PSP_MEMORY_PARTITION_KERNEL;
	option.mpiddata = PSP_MEMORY_PARTITION_KERNEL;
	option.position = 0;
	option.access = 1;

	SceUID modid = sceKernelLoadModule(path, 0, &option);
	if (modid < 0) {
		*outModId = -1;
		return modid;
	}
	*outModId = modid;

	int status = 0;
	int res = sceKernelStartModule(modid, 0, NULL, &status, NULL);
	if (res < 0) {
		if (sceKernelUnloadModule(modid) >= 0) {
			*outModId = -1;
		}
		return res;
	}
	return 0;
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
int oslInitUsbStorage() {
	u32 retVal = 0;

	if (usbReady) {
		return 0;
	}

	// Clean up any drivers/modules retained from an earlier failed teardown before re-initializing
	if (oslUsbTeardown() != 0) {
		return -1;
	}

	// Load and start necessary kernel modules
	const char *modulePaths[] = {
		"flash0:/kd/chkreg.prx",
		"flash0:/kd/npdrm.prx",
		"flash0:/kd/semawm.prx",
		"flash0:/kd/usbstor.prx",
		"flash0:/kd/usbstormgr.prx",
		"flash0:/kd/usbstorms.prx",
		"flash0:/kd/usbstorboot.prx",
		"flash0:/kd/usbdevice.prx"
	};

	for (int i = 0; i < 8; i++) {
		if (oslLoadStartKernelModule(modulePaths[i], &modules[i]) < 0) {
			for (int j = i - 1; j >= 0; j--) {
				oslStopUnloadModule(&modules[j]);
			}
			return -1; // Error loading or starting module
		}
	}

	// Start USB bus driver
	retVal = sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0);
	if (retVal != 0) {
		oslUsbTeardown();
		return -6; // Error starting USB bus driver
	}
	usbBusStarted = 1;

	// Start USB storage driver
	retVal = sceUsbStart(PSP_USBSTOR_DRIVERNAME, 0, 0);
	if (retVal != 0) {
		oslUsbTeardown();
		return -7; // Error starting USB storage driver
	}
	usbStorStarted = 1;

	// Set the USB storage capacity (e.g., 8 MB)
	retVal = sceUsbstorBootSetCapacity(0x800000);
	if (retVal != 0) {
		oslUsbTeardown();
		return -8; // Error setting USB storage capacity
	}

	usbReady = 1;
	return 0;
}

int oslStartUsbStorage() {
	return sceUsbActivate(0x1c8); // 0x1c8 is the USB PID for storage
}

int oslStopUsbStorage() {
	int retVal = sceUsbDeactivate(0x1c8); // Deactivate USB storage

	// Send IOCTL to prevent file corruption on the memory stick
	sceIoDevctl("fatms0:", 0x0240D81E, NULL, 0, NULL, 0);

	return retVal;
}

int oslDeinitUsbStorage() {
	usbReady = 0;

	// Stop USB storage if it is still active
	if (usbBusStarted || usbStorStarted) {
		unsigned long state = oslGetUsbState();
		if (state & PSP_USB_ACTIVATED) {
			oslStopUsbStorage();
		}
	}

	// Stop USB drivers and unload loaded modules only once all drivers have stopped
	return oslUsbTeardown();
}
