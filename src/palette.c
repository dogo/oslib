#include "oslib.h"
#include <limits.h>

/*
    PALETTE
 */

OSL_PALETTE *oslCreatePaletteEx(int size, int location, short pixelFormat) {
	if (size <= 0 || size > SHRT_MAX || pixelFormat < OSL_PF_5650 || pixelFormat > OSL_PF_8888) {
		return NULL;
	}

	size_t byteSize = ((size_t)size * (size_t)osl_pixelWidth[pixelFormat]) >> 3;
	OSL_PALETTE *p = (OSL_PALETTE *)malloc(sizeof(OSL_PALETTE));
	if (!p) return NULL;

	p->pixelFormat = pixelFormat;
	p->nElements = size;
	p->location = location;

	if (location == OSL_IN_RAM) {
		p->data = memalign(16, byteSize);
	} else if (location == OSL_IN_VRAM) {
		p->data = oslVramMgrAllocBlock((int)byteSize);
	} else {
		p->data = NULL;
	}

	// Missed allocation
	if (!p->data) {
		free(p);
		return NULL;
	}

	memset(p->data, 0, byteSize);
	return p;
}

OSL_PALETTE *oslCreatePaletteFrom(void *data, int size, short pixelFormat) {
	OSL_PALETTE *p = (OSL_PALETTE *)malloc(sizeof(OSL_PALETTE));
	if (!p) return NULL;

	// We'll not free it later
	p->location = OSL_IN_NONE;
	p->pixelFormat = pixelFormat;
	p->nElements = size;
	p->data = data;

	return p;
}

void oslDeletePalette(OSL_PALETTE *p) {
	if (!p) return;

	if (p->location == OSL_IN_RAM) {
		free(p->data);
	} else if (p->location == OSL_IN_VRAM) {
		oslVramMgrFreeBlock(p->data, (p->nElements * osl_pixelWidth[p->pixelFormat]) >> 3);
	}

	free(p);
}

void oslUncachePalette(OSL_PALETTE *pal) {
	sceKernelDcacheWritebackInvalidateRange(pal->data, (pal->nElements * osl_pixelWidth[pal->pixelFormat]) >> 3);

	// To re-upload next time :)
	if (pal == osl_curPalette) {
		osl_curPalette = NULL;
	}
}

int oslGetPaletteColor(OSL_PALETTE *p, int index) {
	u32 value = 0;
	if (!p || !p->data || index < 0 || index >= p->nElements ||
	    p->pixelFormat < OSL_PF_5650 || p->pixelFormat > OSL_PF_8888) {
		return 0;
	}
	if (osl_pixelWidth[p->pixelFormat] == 32) {
		value = ((u32 *)p->data)[index];
	} else if (osl_pixelWidth[p->pixelFormat] == 16) {
		value = ((u16 *)p->data)[index];
	}

	return value;
}
