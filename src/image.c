#include "oslib.h"
#include <limits.h>
#include <stdint.h>

int osl_autoSwizzleImages = 1;

/*
        Crée une image

        L'image fera en réalité sysSizeX*sizeY*pixelDepth octets (sizeY aligné à 8).
 */
OSL_IMAGE *oslCreateImage(int larg, int haut, short location, short pixelFormat) {
	if (larg <= 0 || haut <= 0 || larg > UINT16_MAX || haut > UINT16_MAX)
		return NULL;
	if (pixelFormat < OSL_PF_5650 || pixelFormat > OSL_PF_8BIT)
		return NULL;

	u32 sysX = (larg > 512) ? (u32)larg : (u32)oslGetNextPower2(larg);
	u32 sysY = (haut > 512) ? (u32)haut : (u32)oslGetNextPower2(haut);

	u32 realX = (osl_alignBuffer & 1) ? sysX : (u32)larg;
	// [OPTIMISER] Apparemment, la largeur doit être alignée au quad-word
	u32 alignX = (u32)(128 / osl_pixelWidth[pixelFormat]);
	if (realX % alignX) {
		realX = ((realX / alignX) + 1) * alignX;
	}
#ifdef PSP
	u32 realY = (u32)haut;
	// Aligner aux 8 pixels
	if (osl_alignBuffer & 2) {
		if (realY & 7)
			realY = (realY & ~7u) + 8u;
	}
#else
	u32 realY = sysY;
#endif

	// Bidouille pour aligner quand même sysSizeX et sysSizeY
	if (larg > 512)
		sysX = realX;
	if (haut > 512)
		sysY = realY;

	if (realX > UINT16_MAX || realY > UINT16_MAX || sysX > UINT16_MAX || sysY > UINT16_MAX)
		return NULL;

	// Taille (en octets) -> pixelWidth est exprimé en bits (calcul en 64 bits pour éviter tout overflow)
	u64 rowBytes = ((u64)realX * (u64)osl_pixelWidth[pixelFormat]) >> 3;
	u64 totalBytes = rowBytes * (u64)realY;
	if (totalBytes == 0 || totalBytes > (u64)(INT_MAX - 63))
		return NULL;

	OSL_IMAGE *img;
	img = (OSL_IMAGE *)malloc(sizeof(OSL_IMAGE));
	if (!img)
		goto _error;
	memset(img, 0, sizeof(OSL_IMAGE));
	img->sizeX = (u16)larg;
	img->sizeY = (u16)haut;
	// Taille
	img->stretchX = larg;
	img->stretchY = haut;
	// Partie de texture
	img->offsetX0 = img->offsetY0 = 0;
	img->offsetX1 = larg, img->offsetY1 = haut;

	img->sysSizeX = (u16)sysX;
	img->sysSizeY = (u16)sysY;
	img->realSizeX = (u16)realX;
	img->realSizeY = (u16)realY;

	img->location = location & OSL_LOCATION_MASK;
	img->pixelFormat = pixelFormat;
	oslImageSetAutoStrip(img, 1);
	oslImageIsSwizzledSet(img, 0);
	oslImageIsCopySet(img, 0);

	img->totalSize = (int)totalBytes;
	img->palette = NULL;

	if (!oslAllocImageData(img, location))
		goto _error;

	return img;

_error:
	if (img)
		free(img);
	return NULL;
}

/*
        Efface une image
 */
void oslDeleteImage(OSL_IMAGE *img) {
	if (img == NULL) {
		return;
	}

	if (!oslImageIsCopy(img)) {
		oslFreeImageData(img);
		if (img->palette)
			oslDeletePalette(img->palette);
	}
	free(img);
}

/*
        Frees data associated to the raw image / texture.
 */
void oslFreeImageData(OSL_IMAGE *img) {
	if (img->data) {
		// Free memory depending on the current location
		if (img->location == OSL_IN_RAM) {
			free(img->data);
			img->data = NULL;
		} else if (img->location == OSL_IN_VRAM) {
			oslVramMgrFreeBlock(img->data, img->totalSize);
			img->data = NULL;
		}
	}
}

/*
        Returns NULL in case of error.

        Be very careful when modifying this function, as oslMoveImageTo relies does some tricky things with this function! Especially, don't free automatically if an image currently exists!
 */
void *oslAllocImageData(OSL_IMAGE *img, int location) {
	location &= OSL_LOCATION_MASK;

#ifndef PSP
	location = OSL_IN_RAM;
#endif

	// If data already exists, first free it
	if (img->data)
		oslFreeImageData(img);

	// Allocate some memory for the new image
	if (img->totalSize <= 0 || (size_t)img->totalSize > SIZE_MAX - 63) {
		return NULL;
	}
	switch (location) {
	case OSL_IN_VRAM:
		img->data = oslVramMgrAllocBlock(img->totalSize);
		break;

	case OSL_IN_RAM:
		// Own whole cache lines (64 bytes): pixels are written through the uncached pointer
		// (oslSetImagePixel), and a line shared with a neighbour's cached writes would be
		// written back over them
		img->data = memalign(64, ((size_t)img->totalSize + 63) & ~(size_t)63);
		break;

	default:
		img->data = NULL;
		break;
	}

	// Zero the padding (the GPU samples it at the edges). Flush after, or dirty lines
	// overwrite pixels later set through the uncached pointer
	if (img->data) {
		memset(img->data, 0, img->totalSize);
		oslUncacheData(img->data, img->totalSize);
	}

	// Don't forget to set its location
	img->location = location;

	// Return a pointer to the new data
	return img->data;
}

void oslUncacheImage(OSL_IMAGE *img) {
	if (img != NULL) {
		oslUncacheImageData(img);
		if (img->palette)
			oslUncachePalette(img->palette);
	}
}

// Copie les données d'une image vers l'autre pour autant que les deux ont des propriétés identiques
void oslCopyImageTo(OSL_IMAGE *imgDst, OSL_IMAGE *imgSrc) {
	if (imgSrc->pixelFormat != imgDst->pixelFormat || imgSrc->totalSize > imgDst->totalSize || imgSrc->realSizeX != imgDst->realSizeX) {
		oslFatalError("oslCopyImageTo: Both images must have the same size and pixel format!");
		return;
	} else {
		// Vide les caches -> pas nécessaire si on indique à l'utilisateur de le faire avant cette copie!
		oslUncacheImageData(imgDst);
		oslUncacheImageData(imgSrc);
		sceDmacMemcpy(imgDst->data, imgSrc->data, imgSrc->totalSize);
		// Set the same swizzled flag for the destination image
		oslImageIsSwizzledSet(imgDst, oslImageIsSwizzled(imgSrc));
		oslUncacheImageData(imgDst);
		//		sceGuCopyImage(imgSrc->pixelFormat,0,0,imgSrc->sizeX,imgSrc->sizeY,imgSrc->realSizeX,imgSrc->data,0,0,imgDst->realSizeX,imgDst->data);
	}
}

void oslClearImage(OSL_IMAGE *img, int color) {
	/*	if (img->location == OSL_IN_VRAM)		{
	                OSL_IMAGE *db = oslGetDrawBuffer();
	                int curAl = osl_currentAlphaEffect, curCo = osl_currentAlphaCoeff;
	                oslSetAlpha(OSL_FX_NONE, 0);
	                oslSetDrawBuffer(img);
	                sceGuClearColor(color);
	                sceGuClear(GU_COLOR_BUFFER_BIT);
	                oslSetAlpha(curAl, curCo);
	                oslSetDrawBuffer(db);
	        }
	        else		{*/
	u32 c64[2];
	// A TESTER!!!!
	if (img->pixelFormat == OSL_PF_5650) {
		color = (((color & 0xff0000) >> 19) << 11) | (((color & 0xff00) >> 10) << 5) | ((color & 0xff) >> 3);
		color = color | (color << 16);
	} else if (img->pixelFormat == OSL_PF_5551) {
		color = (((color & 0xff000000) >> 31) << 15) | (((color & 0xff0000) >> 19) << 10) | (((color & 0xff00) >> 11) << 5) | ((color & 0xff) >> 3);
		color = color | (color << 16);
	} else if (img->pixelFormat == OSL_PF_4444) {
		color = (((color & 0xff000000) >> 28) << 12) | (((color & 0xff0000) >> 20) << 8) | (((color & 0xff00) >> 12) << 4) | ((color & 0xff) >> 4);
		color = color | (color << 16);
	} else if (img->pixelFormat == OSL_PF_8BIT)
		color = color | (color << 8) | (color << 16) | (color << 24);
	else if (img->pixelFormat == OSL_PF_4BIT)
		color = color | (color << 4) | (color << 8) | (color << 12) | (color << 16) | (color << 20) | (color << 24) | (color << 28);
	c64[0] = color;
	c64[1] = color;
	oslFasterMemset((u64 *)img->data, (u64 *)c64, img->totalSize);
	oslUncacheImageData(img);
	//	}
}

OSL_IMAGE *oslCreateImageCopy(OSL_IMAGE *src, int newLocation) {
	OSL_IMAGE *img;
	if (!src)
		return NULL;
	img = oslCreateImage(src->sizeX, src->sizeY, newLocation, src->pixelFormat);
	if (img)
		oslCopyImageTo(img, src);
	return img;
}

OSL_IMAGE *oslCreateSwizzledImage(OSL_IMAGE *src, int newLocation) {
	OSL_IMAGE *img;
	if (!src)
		return NULL;
	if (oslImageIsSwizzled(src))
		return NULL;
	img = oslCreateImage(src->sizeX, src->sizeY, newLocation, src->pixelFormat);
	if (img)
		oslSwizzleImageTo(img, src);
	return img;
}

// Vérifie s'il y a besoin de faire un strip blit et le fait. Retourne 1 si le blit a été fait, 0 s'il faut blitter normalement.
// Attention: ne supporte pas la rotation ou les déformations avancées!
// ATTENTION: UTILISER LA VFPU!
int oslVerifyStripBlit(OSL_IMAGE *img) {
	int i, uf, size;
	float xd, xf, zoomX;
	// Ne tient pas dans une page
	size = (int)img->offsetX1 - (int)img->offsetX0;
	// This routine doesn't support rotation.
	if (size > OSL_SLICE_SIZE /*&& img->angle==0 && img->centerX==0 && img->centerY==0*/) {
		OSL_PRECISE_VERTEX *vertices;

		zoomX = (float)img->stretchX / size;
		for (i = 0; i < size; i += OSL_SLICE_SIZE) {
			vertices = (OSL_PRECISE_VERTEX *)sceGuGetMemory(2 * sizeof(OSL_PRECISE_VERTEX));
			if ((i + OSL_SLICE_SIZE) > size)
				uf = size;
			else
				uf = i + OSL_SLICE_SIZE;
			// Cut on whole screen pixels and derive u from them, so each piece continues the UV
			// interpolation exactly where an unstripped sprite would (no shift on fractional zooms).
			xd = (int)(i * zoomX + 0.5f);
			xf = uf == size ? img->stretchX : (int)(uf * zoomX + 0.5f);

			// Sprites, not triangle strips: the two triangles of a quad break texel ties differently
			// (a diagonal jag on scaled draws); a sprite samples exactly like the unstripped blit.
			vertices[0].u = img->offsetX0 + xd / zoomX;
			vertices[0].v = img->offsetY0;
			vertices[0].x = img->x + xd;
			vertices[0].y = img->y;
			vertices[0].z = 0;

			vertices[1].u = img->offsetX0 + (uf == size ? size : xf / zoomX);
			vertices[1].v = img->offsetY1;
			vertices[1].x = img->x + xf;
			vertices[1].y = img->y + img->stretchY;
			vertices[1].z = 0;

			sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, vertices);
		}
		return 1;
	} else
		return 0;
}

void oslSetTexture(OSL_IMAGE *img) {
	// int wasEnable = osl_textureEnabled;
	oslEnableTexturing();
	if (img->palette && osl_curPalette != img->palette) {
		osl_curPalette = img->palette;
		// Change la palette
		sceGuClutMode(img->palette->pixelFormat, 0, 0xff, 0);
		// Uploade la palette
		sceGuClutLoad((img->palette->nElements >> 3), img->palette->data);
	}
	if (osl_curTexture != img->data) {
		osl_curTexture = img->data;
		// Change la texture
		sceGuTexMode(img->pixelFormat, 0, 0, oslImageIsSwizzled(img));
		//		sceGuTexFunc(GU_TFX_REPLACE, img->pixelFormat==OSL_PF_5650?GU_TCC_RGB:GU_TCC_RGBA);
		sceGuTexImage(0, img->sysSizeX, img->sysSizeY, img->realSizeX, img->data);
	}

	/*if (!wasEnable)
	    oslDisableTexturing();*/
}

OSL_IMAGE *oslCreateImageTile(OSL_IMAGE *img, int offsetX0, int offsetY0, int offsetX1, int offsetY1) {
	OSL_IMAGE *newImg;
	newImg = (OSL_IMAGE *)malloc(sizeof(OSL_IMAGE));
	if (!newImg)
		return NULL;
	memcpy(newImg, img, sizeof(OSL_IMAGE));
	oslImageIsCopySet(newImg, 1);
	oslSetImageTile(newImg, offsetX0, offsetY0, offsetX1, offsetY1);
	return newImg;
}

OSL_IMAGE *oslCreateImageTileSize(OSL_IMAGE *img, int offsetX0, int offsetY0, int width, int height) {
	OSL_IMAGE *newImg;
	newImg = (OSL_IMAGE *)malloc(sizeof(OSL_IMAGE));
	if (!newImg)
		return NULL;
	memcpy(newImg, img, sizeof(OSL_IMAGE));
	oslImageIsCopySet(newImg, 1);
	oslSetImageTileSize(newImg, offsetX0, offsetY0, width, height);
	return newImg;
}

void oslSetImageFrame(OSL_IMAGE *img, int frame) {
	if (!img || img->frameSizeX <= 0 || img->frameSizeY <= 0)
		return;
	u32 framesPerLine = (u32)img->sizeX / (u32)img->frameSizeX;
	if (framesPerLine == 0)
		return;
	u32 line = (u32)frame / framesPerLine;

	img->offsetX0 = (frame - (int)(line * framesPerLine)) * img->frameSizeX;
	img->offsetY0 = (int)line * img->frameSizeY;
	img->offsetX1 = img->offsetX0 + img->frameSizeX;
	img->offsetY1 = img->offsetY0 + img->frameSizeY;
	img->stretchX = img->frameSizeX;
	img->stretchY = img->frameSizeY;
}

int oslImageLocationIsSwizzled(int location) {
	return ((osl_autoSwizzleImages && !(location & OSL_UNSWIZZLED)) || (location & OSL_SWIZZLED));
}
