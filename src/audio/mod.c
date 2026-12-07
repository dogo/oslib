#include "oslib.h"
#include <mikmod.h>

#ifdef PSP
#include <pspthreadman.h>
#endif

static int osl_modPlaying = 0;
static int osl_modInitialized = 0;
static int osl_modFrequency = 44100;
static int osl_modStereo = 1;
static int osl_modShift = 0;

static OSL_SOUND *osl_modCurrent;
static SceUID osl_modSema = -1;
static int osl_modDriversRegistered;

static SceUID oslModSemaphore(void) {
	unsigned int flags = sceKernelCpuSuspendIntr();
	SceUID sema = osl_modSema;
	sceKernelCpuResumeIntr(flags);
	return sema;
}

static SceUID oslModCreateSemaphore(void) {
	SceUID sema = oslModSemaphore();
	if (sema >= 0)
		return sema;

	SceUID candidate = sceKernelCreateSema("osl_mod", 0, 1, 1, NULL);
	unsigned int flags = sceKernelCpuSuspendIntr();
	if (osl_modSema < 0)
		osl_modSema = candidate;
	sema = osl_modSema;
	sceKernelCpuResumeIntr(flags);
	if (candidate >= 0 && candidate != sema)
		sceKernelDeleteSema(candidate);
	return sema;
}

static int oslModLock(SceUID sema) {
	return sema >= 0 && sceKernelWaitSema(sema, 1, NULL) == 0;
}

static void oslModUnlock(SceUID sema) {
	sceKernelSignalSema(sema, 1);
}

static BOOL PSP_IsThere(void) {
	return 1;
}

static BOOL PSP_Init(void) {
	if (VC_Init()) {
		return 1;
	}

	return 0;
}

static void PSP_Exit(void) {
	VC_Exit();
}

static BOOL PSP_Reset(void) {
	VC_Exit();
	return VC_Init();
}

static BOOL PSP_PlayStart(void) {
	if (VC_PlayStart())
		return 1;
	osl_modPlaying = 1;
	return 0;
}

static void PSP_PlayStop(void) {
	osl_modPlaying = 0;
	VC_PlayStop();
}

static void PSP_Update(void) {
}

// Driver structure for MikMod to use PSP audio
MIKMODAPI MDRIVER drv_psp = {
	NULL,
	"PSP Audio",
	"PSP Output Driver v1.0 - by Jim Shaw",
	0, 255,
	"psp",
	NULL,
	NULL,
	PSP_IsThere,
	(void *)VC_SampleLoad,
	VC_SampleUnload,
	VC_SampleSpace,
	VC_SampleLength,
	PSP_Init,
	PSP_Exit,
	PSP_Reset,
	VC_SetNumVoices,
	PSP_PlayStart,
	PSP_PlayStop,
	PSP_Update,
	NULL,
	VC_VoiceSetVolume,
	VC_VoiceGetVolume,
	VC_VoiceSetFrequency,
	VC_VoiceGetFrequency,
	VC_VoiceSetPanning,
	VC_VoiceGetPanning,
	VC_VoicePlay,
	VC_VoiceStop,
	VC_VoiceStopped,
	VC_VoiceGetPosition,
	VC_VoiceRealVolume
};

/*
    Callbacks for MOD sound playback
 */
void oslAudioCallback_PlaySound_MOD(OSL_SOUND *s) {
	SceUID sema = oslModSemaphore();
	if (!oslModLock(sema))
		return;
	if (s && s->data) {
		md_mode = DMODE_16BITS | DMODE_STEREO | DMODE_SOFT_MUSIC;
		md_mixfreq = osl_modFrequency;
		Player_Stop();
		osl_modCurrent = s;
		Player_Start((MODULE *)s->data);
		Player_SetPosition(0);
	}
	oslModUnlock(sema);
}

static void oslModStopCurrent(OSL_SOUND *s) {
	if (s && osl_modCurrent == s) {
		Player_Stop();
		osl_modCurrent = NULL;
	}
}

void oslAudioCallback_StopSound_MOD(OSL_SOUND *s) {
	SceUID sema = oslModSemaphore();
	if (oslModLock(sema)) {
		oslModStopCurrent(s);
		oslModUnlock(sema);
	}
}

int oslAudioCallback_AudioCallback_MOD(unsigned int i, void *buf, unsigned int length) {
	SceUID sema = oslModSemaphore();
	if (oslModLock(sema)) {
		if (osl_modPlaying && osl_modCurrent && i < OSL_NUM_AUDIO_CHANNELS &&
		    osl_modCurrent == osl_audioVoices[i].sound) {
			md_mixfreq = osl_modFrequency;
			VC_WriteBytes(buf, length << 2);
			int active = Player_Active();
			if (!active)
				osl_modCurrent = NULL;
			oslModUnlock(sema);
			return active ? 1 : 0;
		}
		oslModUnlock(sema);
	}
	memset(buf, 0, length << 2);
	return 0;
}

VIRTUAL_FILE **oslAudioCallback_ReactiveSound_MOD(OSL_SOUND *s, VIRTUAL_FILE *f) {
	// Reactivate a MOD sound (not implemented)
	return NULL;
}

VIRTUAL_FILE *oslAudioCallback_StandBy_MOD(OSL_SOUND *s) {
	// Put a MOD sound on standby (not implemented)
	return NULL;
}

void oslAudioCallback_DeleteSound_MOD(OSL_SOUND *s) {
	SceUID sema = oslModSemaphore();
	if (!oslModLock(sema))
		return;
	if (s && s->data) {
		oslModStopCurrent(s);
		Player_Free((MODULE *)s->data);
		s->data = NULL;
	}
	oslModUnlock(sema);
}

/*
    Error handler for MikMod errors
 */
void oslHandleModError(void) {
	oslDebug("_mm_critical %i\nmm_errno %i\n%s", MikMod_critical, MikMod_errno, MikMod_strerror(MikMod_errno));
}

/*
    Set the sample rate and stereo configuration for MOD playback
    Example:
        oslSetModSampleRate(11025, 2); // Low CPU, bad sound
        oslSetModSampleRate(22050, 1); // Low CPU, medium sound
        oslSetModSampleRate(44100, 0); // Normal CPU, good sound
 */
static void oslModSetRate(int freq, int stereo, int shift) {
	osl_modFrequency = freq;
	osl_modStereo = stereo;
	osl_modShift = shift;
}

void oslSetModSampleRate(int freq, int stereo, int shift) {
	unsigned int flags = sceKernelCpuSuspendIntr();
	SceUID sema = osl_modSema;
	if (sema < 0)
		oslModSetRate(freq, stereo, shift);
	sceKernelCpuResumeIntr(flags);

	if (oslModLock(sema)) {
		oslModSetRate(freq, stereo, shift);
		oslModUnlock(sema);
	}
}

OSL_SOUND *oslLoadSoundFileMOD(const char *filename, int stream) {
	OSL_SOUND *s;
	MODULE *mf;

	SceUID sema = oslModCreateSemaphore();
	if (!oslModLock(sema)) {
		oslHandleLoadNoFailError(filename);
		return NULL;
	}
	if (!osl_modInitialized) {
		if (!osl_modDriversRegistered) {
			MikMod_RegisterAllLoaders();
			MikMod_RegisterDriver(&drv_psp);
			osl_modDriversRegistered = 1;
		}

		md_mode = DMODE_16BITS | DMODE_STEREO | DMODE_SOFT_MUSIC;
		if (MikMod_Init("") != 0) {
			oslModUnlock(sema);
			oslHandleLoadNoFailError(filename);
			return NULL;
		}
		osl_modInitialized = 1;
	}

	s = (OSL_SOUND *)malloc(sizeof(OSL_SOUND));
	if (s) {
		memset(s, 0, sizeof(OSL_SOUND));
		mf = Player_Load((char *)filename, 128, 0);
		oslModUnlock(sema);
		if (mf) {
			// Populate the OSL_SOUND structure with the loaded MOD file
			s->data = (void *)mf;
			s->endCallback = NULL;  // No end callback for MOD files
			s->volumeLeft = s->volumeRight = OSL_VOLUME_MAX;
			s->format = 0;          // No special format
			s->mono = 0;            // Always stereo output
			s->divider = OSL_FMT_44K; // Default to 44K format
			s->isStreamed = 0;      // MOD files are never streamed
			s->numSamples = 0;      // Default value

			// Assign callback functions
			s->audioCallback = oslAudioCallback_AudioCallback_MOD;
			s->playSound = oslAudioCallback_PlaySound_MOD;
			s->stopSound = oslAudioCallback_StopSound_MOD;
			s->standBySound = oslAudioCallback_StandBy_MOD;
			s->reactiveSound = oslAudioCallback_ReactiveSound_MOD;
			s->deleteSound = oslAudioCallback_DeleteSound_MOD;
		} else {
			free(s);
			s = NULL;
		}
	} else {
		oslModUnlock(sema);
	}

	if (!s) {
		oslHandleLoadNoFailError(filename);
	}

	return s;
}
