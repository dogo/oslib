/*
 * Host-side stand-in for the PSP SDK pieces used by the audio and file sources.
 * sceIo* map onto POSIX so sources read real files; the kernel/utility/codec
 * calls are declared here and defined by the test that needs them.
 */
#ifndef OSL_HOST_PSPSDK_H
#define OSL_HOST_PSPSDK_H

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

typedef int32_t s32;
typedef int SceUID;
typedef unsigned int SceSize;

#define PSP_O_RDONLY O_RDONLY
#define PSP_O_WRONLY O_WRONLY
#define PSP_O_RDWR O_RDWR
#define PSP_O_CREAT O_CREAT
#define PSP_O_TRUNC O_TRUNC
#define PSP_SEEK_SET SEEK_SET
#define PSP_SEEK_CUR SEEK_CUR
#define PSP_SEEK_END SEEK_END

static inline SceUID sceIoOpen(const char *file, int flags, int mode) {
	return open(file, flags, mode);
}

static inline int sceIoClose(SceUID fd) {
	return close(fd);
}

static inline int sceIoRead(SceUID fd, void *data, SceSize size) {
	return (int)read(fd, data, size);
}

static inline int sceIoWrite(SceUID fd, const void *data, SceSize size) {
	return (int)write(fd, data, size);
}

// The PSP's mode bits (pspiofilemgr_stat.h); sceIoGetstat returns 0x80010002 for a missing path
#define FIO_S_IFMT 0xF000
#define FIO_S_IFDIR 0x1000
#define FIO_S_IFREG 0x2000
#define FIO_S_ISDIR(m) (((m) & FIO_S_IFMT) == FIO_S_IFDIR)

typedef struct SceIoStat {
	unsigned int st_mode;
} SceIoStat;

static inline int sceIoGetstat(const char *file, SceIoStat *stat_) {
	struct stat st;
	if (stat(file, &st) < 0) return (int)0x80010002;
	stat_->st_mode = S_ISDIR(st.st_mode) ? FIO_S_IFDIR : FIO_S_IFREG;
	return 0;
}

static inline int sceIoRemove(const char *file) {
	return unlink(file);
}

// Like the memory stick's FAT: no rename over an existing file (0x80010011, checked on a PSP)
static inline int sceIoRename(const char *oldname, const char *newname) {
	if (access(newname, F_OK) == 0) return (int)0x80010011;
	return rename(oldname, newname);
}

static inline int sceIoLseek32(SceUID fd, int offset, int whence) {
	return (int)lseek(fd, offset, whence);
}

// glibc only declares memalign in <malloc.h>, macOS not at all
static inline void *osl_host_memalign(size_t align, size_t size) {
	void *p = NULL;
	return posix_memalign(&p, align, size) ? NULL : p;
}

#define memalign osl_host_memalign

#define PSP_MEMORY_PARTITION_KERNEL 1
#define PSP_MEMORY_PARTITION_USER 2
#define PSP_AV_MODULE_AVCODEC 0

typedef struct SceKernelLMOption {
	SceSize size;
	SceUID mpidtext;
	SceUID mpiddata;
	unsigned int flags;
	char position;
	char access;
	char creserved[2];
} SceKernelLMOption;

int sceKernelDevkitVersion(void);
SceUID sceKernelLoadModule(const char *path, int flags, SceKernelLMOption *option);
int sceKernelStartModule(SceUID modid, SceSize argsize, void *argp, int *status, void *option);
int sceKernelStopModule(SceUID modid, SceSize argsize, void *argp, int *status, void *option);
int sceKernelUnloadModule(SceUID modid);
int sceIoDevctl(const char *dev, unsigned int cmd, void *indata, int inlen, void *outdata, int outlen);
int sceUtilityLoadAvModule(int module);
SceUID pspSdkLoadStartModule(const char *filename, int mpid);

// Threads and audio output, for audio.c
typedef int (*SceKernelThreadEntry)(SceSize args, void *argp);
SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int initPriority, int stackSize,
                             unsigned int attr, void *option);
int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp);
int sceKernelWaitThreadEnd(SceUID thid, unsigned int *timeout);
int sceKernelDeleteThread(SceUID thid);
int sceKernelExitDeleteThread(int status);
int sceKernelGetThreadId(void);
int sceKernelDelayThread(unsigned int delay);
SceUID sceKernelCreateSema(const char *name, int attr, int initial, int max, void *option);
int sceKernelDeleteSema(SceUID sema);
int sceKernelWaitSema(SceUID sema, int count, unsigned int *timeout);
int sceKernelSignalSema(SceUID sema, int count);
unsigned int sceKernelCpuSuspendIntr(void);
void sceKernelCpuResumeIntr(unsigned int flags);
int sceAudioChReserve(int channel, int samplecount, int format);
int sceAudioChRelease(int channel);
int sceAudioOutputPannedBlocking(int channel, int leftvol, int rightvol, void *buf);
int sceAudioChangeChannelConfig(int channel, int format);
int sceAudioSetChannelDataLen(int channel, int samplecount);

#define PSP_POWER_CB_POWER_SWITCH 0x80000000
#define PSP_POWER_CB_RESUME_COMPLETE 0x00040000

int sceDisplayWaitVblankStart(void);

#ifdef OSL_TEST_DIALOGS
struct SceKernelVplOptParam;
SceUID sceKernelCreateVpl(const char *name, int part, int attr, SceSize size, struct SceKernelVplOptParam *opt);
int sceKernelAllocateVpl(SceUID uid, SceSize size, void **data, unsigned int *timeout);
int sceKernelFreeVpl(SceUID uid, void *data);
int sceKernelDeleteVpl(SceUID uid);
#endif

#ifdef OSL_TEST_MESSAGEBOX
typedef struct {
	unsigned int TimeStamp, Buttons;
	unsigned char Lx, Ly, Rsrv[6];
} SceCtrlData;

#define PSP_CTRL_HOME 0x10000
#define PSP_HPRM_PLAYPAUSE 0x01
#define PSP_HPRM_FORWARD 0x04
#define PSP_HPRM_BACK 0x08
#define PSP_HPRM_VOL_UP 0x10
#define PSP_HPRM_VOL_DOWN 0x20
#define PSP_HPRM_HOLD 0x80

int sceCtrlSetSamplingCycle(int cycle);
int sceCtrlSetSamplingMode(int mode);
int sceCtrlPeekBufferPositive(SceCtrlData *data, int count);
int scePowerTick(int type);
int sceHprmIsRemoteExist(void);
int sceHprmPeekCurrentKey(u32 *keys);
#endif

#endif
