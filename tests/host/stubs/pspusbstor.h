/* Host-side stand-in for pspusbstor.h; tests define the functions. */
#ifndef OSL_HOST_PSPUSBSTOR_H
#define OSL_HOST_PSPUSBSTOR_H

#define PSP_USBSTOR_DRIVERNAME "USBStor_Driver"

int sceUsbstorBootSetCapacity(unsigned int size);

#endif
