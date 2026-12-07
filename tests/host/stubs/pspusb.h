/* Host-side stand-in for pspusb.h; tests define the functions. */
#ifndef OSL_HOST_PSPUSB_H
#define OSL_HOST_PSPUSB_H

#define PSP_USBBUS_DRIVERNAME "USBBusDriver"
#define PSP_USB_ACTIVATED 0x200
#define PSP_USB_CABLE_CONNECTED 0x020
#define PSP_USB_CONNECTION_ESTABLISHED 0x002

int sceUsbStart(const char *driverName, int size, void *args);
int sceUsbStop(const char *driverName, int size, void *args);
int sceUsbActivate(unsigned int pid);
int sceUsbDeactivate(unsigned int pid);
int sceUsbGetState(void);

#endif
