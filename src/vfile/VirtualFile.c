#include "oslib.h"
#include <limits.h>

/*
    Note: seek ne retourne plus rien!
 */

VIRTUAL_FILE_SOURCE *VirtualFileSources[VF_MAX_SOURCES];
int VirtualFileSourcesNb = 0;
int VF_MEMORY = -1;
// List of files for RAM based devices
OSL_VIRTUALFILENAME *osl_virtualFileList;
// Number of entries
int osl_virtualFileListNumber = 0;
// For system use
int osl_virtualFileListSize;
int osl_defaultVirtualFileSource = -1;
const char *osl_tempFileName = "*tmp*";
OSL_VIRTUALFILENAME osl_tempFile;

#define DEFAULT_TABLE_SIZE 128
#define BLOCK_SIZE (4 * 1024) // 4KB blocks for file reads
#define SMALL_BLOCK_SIZE 16


// Registers a new source
int VirtualFileRegisterSource(VIRTUAL_FILE_SOURCE *vfs) {
	// Check for free space
	if (VirtualFileSourcesNb >= VF_MAX_SOURCES)
		return -1;
	// Add the source
	VirtualFileSources[VirtualFileSourcesNb] = vfs;
	return VirtualFileSourcesNb++;
}

VIRTUAL_FILE *VirtualFileOpen(void *param1, int param2, int type, int mode) {
	VIRTUAL_FILE *f = NULL;
	if (type == VF_AUTO) {
		if (param2 == 0) {
			OSL_VIRTUALFILENAME *file = oslFindFileInVirtualFilenameList((const char *)param1, type);
			if (file) {
				param1 = file->data;
				param2 = file->size;
				type = *file->type;
			} else {
				type = osl_defaultVirtualFileSource;
			}
		}
	}

	if (type >= 0 && type < VirtualFileSourcesNb && VirtualFileSources[type] && VirtualFileSources[type]->fOpen) {
		f = (VIRTUAL_FILE *)malloc(sizeof(*f));
		if (f) {
			memset(f, 0, sizeof(*f));
			f->type = (unsigned short)type;
			if (!VirtualFileGetSource(f)->fOpen(param1, param2, type, mode, f)) {
				free(f);
				f = NULL;
			}
		}
	}
	return f;
}

int VirtualFileClose(VIRTUAL_FILE *f) {
	if (!f)
		return 0;
	int result = 0;
	if (f->type < VirtualFileSourcesNb && VirtualFileSources[f->type] && VirtualFileSources[f->type]->fClose)
		result = VirtualFileGetSource(f)->fClose(f);
	free(f);
	return result;
}

/*
    Default source: Memory
 */
int vfsMemOpen(void *param1, int param2, int type, int mode, VIRTUAL_FILE *f) {
	// Is it a filename?
	if (param2 == 0) {
		OSL_VIRTUALFILENAME *file = oslFindFileInVirtualFilenameList((const char *)param1, type);
		if (file) {
			param1 = file->data;
			param2 = file->size;
		}
	}

	// Initialize memory block
	f->offset = 0;
	f->ioPtr = param1;
	f->maxSize = param2;
	f->mode = mode; // Store the open mode for validation
	return 1;
}

int vfsMemClose(VIRTUAL_FILE *f) {
	// Memory-based files don't need cleanup
	// The memory pointed to by f->ioPtr is managed externally
	// The VIRTUAL_FILE structure itself is freed by VirtualFileClose()
	(void)f; // Suppress unused parameter warning
	return 1;
}

int vfsMemWrite(const void *ptr, size_t size, size_t n, VIRTUAL_FILE *f) {
	int realSize = size * n, writeSize = 0;

	// Check if write is allowed
	if (f->mode == VF_O_READ) {
		return 0; // Cannot write in read-only mode
	}

	if (f->ioPtr) {
		// Overflow?
		writeSize = oslMin(realSize, f->maxSize - f->offset);
		if (writeSize > 0) {
			memcpy((char *)f->ioPtr + f->offset, ptr, writeSize);
			f->offset += writeSize;
		}
	}
	return writeSize;
}

int vfsMemRead(void *ptr, size_t size, size_t n, VIRTUAL_FILE *f) {
	int readSize = 0, realSize = size * n;

	// Check if read is allowed
	if (f->mode == VF_O_WRITE) {
		return 0; // Cannot read in write-only mode
	}

	if (f->ioPtr) {
		// min => avoid overflow
		readSize = oslMin(realSize, f->maxSize - f->offset);
		if (readSize > 0) {
			memcpy(ptr, (char *)f->ioPtr + f->offset, readSize);
			f->offset += readSize;
		}
	}
	return readSize;
}

int vfsMemGetc(VIRTUAL_FILE *f) {
	unsigned char car;
	// Safety case for files
	if (VirtualFileRead(&car, sizeof(car), 1, f) < 1)
		return -1;
	else
		return (int)car;
}

int vfsMemPutc(int caractere, VIRTUAL_FILE *f) {
	unsigned char car = caractere;

	// Check if write is allowed
	if (f->mode == VF_O_READ) {
		return -1; // Cannot write in read-only mode
	}

	if (VirtualFileWrite(&car, sizeof(car), 1, f) < 1)
		return -1;
	else
		return caractere;
}

char *vfsMemGets(char *str, int maxLen, VIRTUAL_FILE *f) {
	const int blockSize = SMALL_BLOCK_SIZE;
	int offset = 0;

	if (!str || maxLen <= 0 || !f)
		return NULL;

	if (maxLen == 1) {
		str[0] = '\0';
		return str;
	}

	while (offset < maxLen - 1) {
		int remaining = (maxLen - 1) - offset;
		size_t maxRead = (size_t)oslMin(remaining, blockSize);
		int size = VirtualFileRead(str + offset, 1, maxRead, f);
		if (size < 0) {
			str[offset] = '\0';
			return NULL;
		}
		if (size == 0) {
			if (offset == 0)
				return NULL;
			str[offset] = '\0';
			return str;
		}
		if ((size_t)size > maxRead)
			size = (int)maxRead;

		for (int i = offset; i < offset + size; i++) {
			// Handle \r and \r\n (Windows)
			if (str[i] == '\r') {
				str[i] = '\0';
				if (i + 1 < offset + size) {
					int consumed = (str[i + 1] == '\n') ? 2 : 1;
					int rewind = (offset + size) - (i + consumed);
					if (rewind > 0)
						VirtualFileSeek(f, -rewind, SEEK_CUR);
				} else {
					char nextChar;
					int nextSize = VirtualFileRead(&nextChar, 1, 1, f);
					if (nextSize > 0 && nextChar != '\n')
						VirtualFileSeek(f, -1, SEEK_CUR);
				}
				return str;
			} else if (str[i] == '\n') {
				str[i] = '\0';
				int rewind = (offset + size) - (i + 1);
				if (rewind > 0)
					VirtualFileSeek(f, -rewind, SEEK_CUR);
				return str;
			}
		}
		offset += size;
	}

	str[offset] = '\0';
	return str;
}

void vfsMemPuts(const char *s, VIRTUAL_FILE *f) {
	// Check if write is allowed
	if (f->mode == VF_O_READ) {
		return; // Cannot write in read-only mode
	}

	VirtualFileWrite(s, strlen(s), 1, f);
}

void vfsMemSeek(VIRTUAL_FILE *f, int offset, int whence) {
	if (f->ioPtr) {
		if (whence == SEEK_SET)
			f->offset = offset;
		else if (whence == SEEK_CUR)
			f->offset += offset;
		else if (whence == SEEK_END)
			f->offset = f->maxSize + offset;
		f->offset = oslMax(oslMin(f->offset, f->maxSize), 0);
	}
}

int vfsMemTell(VIRTUAL_FILE *f) {
	return f->offset;
}

int vfsMemEof(VIRTUAL_FILE *f) {
	return (f->offset >= f->maxSize);
}

VIRTUAL_FILE_SOURCE vfsMemory = {
	vfsMemOpen,
	vfsMemClose,
	vfsMemRead,
	vfsMemWrite,
	vfsMemGetc,
	vfsMemPutc,
	vfsMemGets,
	vfsMemPuts,
	vfsMemSeek,
	vfsMemTell,
	vfsMemEof,
};

// Adds files to the list
int oslAddVirtualFileList(OSL_VIRTUALFILENAME *vfl, int numberOfEntries) {
	if (!vfl || numberOfEntries <= 0)
		return 0;
	// Need to allocate more?
	if (numberOfEntries + osl_virtualFileListNumber > osl_virtualFileListSize) {
		int finalSize = numberOfEntries + osl_virtualFileListNumber;
		OSL_VIRTUALFILENAME *v;
		// Align (reallocate in blocks of DEFAULT_TABLE_SIZE)
		if (finalSize % DEFAULT_TABLE_SIZE > 0)
			finalSize = finalSize - finalSize % DEFAULT_TABLE_SIZE + DEFAULT_TABLE_SIZE;
		v = (OSL_VIRTUALFILENAME *)realloc(osl_virtualFileList, finalSize * sizeof(OSL_VIRTUALFILENAME));
		if (v) {
			osl_virtualFileList = v;
			osl_virtualFileListSize = finalSize;
		} else {
			// Allocation failed
			return 0;
		}
	}
	// Copy the new entries
	memcpy(osl_virtualFileList + osl_virtualFileListNumber, vfl, numberOfEntries * sizeof(OSL_VIRTUALFILENAME));
	osl_virtualFileListNumber += numberOfEntries;
	return 1;
}

void oslRemoveVirtualFileList(OSL_VIRTUALFILENAME *vfl, int numberOfEntries) {
	if (!vfl || numberOfEntries <= 0 || !osl_virtualFileList || numberOfEntries > osl_virtualFileListNumber)
		return;

	size_t patternBytes = (size_t)numberOfEntries * sizeof(*vfl);
	OSL_VIRTUALFILENAME stackCopy[4];
	OSL_VIRTUALFILENAME *heapCopy = NULL;
	const OSL_VIRTUALFILENAME *pattern;

	// Copy the target entries before compacting: vfl may point into osl_virtualFileList itself
	if ((size_t)numberOfEntries <= sizeof(stackCopy) / sizeof(stackCopy[0])) {
		memcpy(stackCopy, vfl, patternBytes);
		pattern = stackCopy;
	} else {
		heapCopy = (OSL_VIRTUALFILENAME *)malloc(patternBytes);
		if (!heapCopy)
			return;
		memcpy(heapCopy, vfl, patternBytes);
		pattern = heapCopy;
	}

	for (int i = 0; i <= osl_virtualFileListNumber - numberOfEntries; i++) {
		// Try to find it in the list
		if (!memcmp(osl_virtualFileList + i, pattern, patternBytes)) {
			// Shift the remaining entries
			if (osl_virtualFileListNumber - i - numberOfEntries > 0)
				memmove(osl_virtualFileList + i, osl_virtualFileList + i + numberOfEntries,
				        (osl_virtualFileListNumber - i - numberOfEntries) * sizeof(*osl_virtualFileList));
			osl_virtualFileListNumber -= numberOfEntries;
			i--;
		}
	}

	free(heapCopy);
}

OSL_VIRTUALFILENAME *oslFindFileInVirtualFilenameList(const char *fname, int type) {
	int i;
	OSL_VIRTUALFILENAME *file;
	if (fname) {
		// Skip the first / (root for libFat)
		if (fname[0] == '/')
			fname++;
		for (i = -1; i < osl_virtualFileListNumber; i++) {
			// Include the temporary file in the search
			if (i == -1)
				file = &osl_tempFile;
			else
				file = osl_virtualFileList + i;
			// Null file type => impossible
			if (!file->type)
				continue;
			// Compare the type and the file name
			if ((type == *file->type || type == VF_AUTO)
			    && !strcmp(fname, file->name))
				return file;
		}
	}
	return NULL;
}

void VirtualFileInit() {
	// Register default sources
	if (VF_MEMORY < 0)
		VF_MEMORY = VirtualFileRegisterSource(&vfsMemory);
	if (VF_FILE < 0)
		VF_FILE = oslInitVfsFile();
	// By default, load from files
	oslSetDefaultVirtualFileSource(VF_FILE);

	// Allocate data for the virtual file list
	if (!osl_virtualFileList) {
		osl_virtualFileList = (OSL_VIRTUALFILENAME *)malloc(DEFAULT_TABLE_SIZE * sizeof(OSL_VIRTUALFILENAME));
		osl_virtualFileListSize = osl_virtualFileList ? DEFAULT_TABLE_SIZE : 0;
	}
	osl_virtualFileListNumber = 0;

	osl_tempFile.name = osl_tempFileName;
	osl_tempFile.type = NULL;
}

// Read an entire file into memory
void *oslReadEntireFileToMemory(VIRTUAL_FILE *f, int *fileSize) {
	if (!f)
		return NULL;

	void *block = NULL;
	int add = 0;
	int size = 0, readSize, finalSize = 0;

	do {
		if (size > INT_MAX - BLOCK_SIZE) {
			free(block);
			return NULL;
		}
		size += BLOCK_SIZE;

		if (block == NULL) {
			// First allocation with malloc
			block = malloc(size);
		} else {
			// Use realloc to expand the memory block
			void *temp = realloc(block, size);
			if (!temp) {
				free(block);
				return NULL;
			}
			block = temp; // Update the block pointer only after successful realloc
		}

		if (!block) {
			return NULL;
		}

		readSize = VirtualFileRead((char *)block + add, 1, BLOCK_SIZE, f);
		if (readSize < 0) {
			free(block);
			return NULL;
		}
		add += BLOCK_SIZE;
		finalSize += readSize;
	} while (readSize >= BLOCK_SIZE);

	if (fileSize) {
		*fileSize = finalSize;
	}

	return block;
}

void oslSetTempFileData(void *data, int size, int *type) {
	osl_tempFile.data = data;
	osl_tempFile.size = size;
	osl_tempFile.type = type;
}
