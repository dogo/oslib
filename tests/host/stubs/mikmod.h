#ifndef OSL_TEST_MIKMOD_H
#define OSL_TEST_MIKMOD_H

#define MIKMODAPI
#define DMODE_16BITS 1
#define DMODE_STEREO 2
#define DMODE_SOFT_MUSIC 4

typedef int BOOL;
typedef struct {
	void *samples;
} MODULE;

typedef struct MDRIVER {
	struct MDRIVER *next;
	const char *name;
	const char *version;
	unsigned char hardVoiceLimit, softVoiceLimit;
	const char *alias;
	const char *help;
	void (*commandLine)(const char *);
	BOOL (*isThere)(void);
	void *sampleLoad;
	void (*sampleUnload)(short);
	unsigned long (*sampleSpace)(int);
	unsigned long (*sampleLength)(int, void *);
	int (*init)(void);
	void (*exit)(void);
	int (*reset)(void);
	int (*setNumVoices)(void);
	int (*playStart)(void);
	void (*playStop)(void);
	void (*update)(void);
	void (*pause)(void);
	void (*voiceSetVolume)(unsigned char, unsigned short);
	unsigned short (*voiceGetVolume)(unsigned char);
	void (*voiceSetFrequency)(unsigned char, unsigned long);
	unsigned long (*voiceGetFrequency)(unsigned char);
	void (*voiceSetPanning)(unsigned char, unsigned long);
	unsigned long (*voiceGetPanning)(unsigned char);
	void (*voicePlay)(unsigned char, short, unsigned long, unsigned long, unsigned long, unsigned long, unsigned short);
	void (*voiceStop)(unsigned char);
	BOOL (*voiceStopped)(unsigned char);
	long (*voiceGetPosition)(unsigned char);
	unsigned long (*voiceRealVolume)(unsigned char);
} MDRIVER;

extern unsigned short md_mode, md_mixfreq;
extern int MikMod_critical, MikMod_errno;

MODULE *Player_Load(const char *filename, int maxVoices, BOOL curious);
void Player_Free(MODULE *module);
void MikMod_free(void *ptr);

static inline void Player_Stop(void) {
}

static inline void Player_Start(MODULE *module) {
}

static inline void Player_SetPosition(unsigned short position) {
}

static inline BOOL Player_Active(void) {
	return 0;
}

static inline void MikMod_RegisterAllLoaders(void) {
}

static inline void MikMod_RegisterDriver(MDRIVER *driver) {
}

static inline int MikMod_Init(const char *options) {
	return 0;
}

static inline const char *MikMod_strerror(int error) {
	return "";
}

static inline int VC_Init(void) {
	return 0;
}

static inline void VC_Exit(void) {
}

static inline int VC_PlayStart(void) {
	return 0;
}

static inline void VC_PlayStop(void) {
}

static inline int VC_SetNumVoices(void) {
	return 0;
}

static inline short VC_SampleLoad(void *sample, int type) {
	return 0;
}

static inline void VC_SampleUnload(short handle) {
}

static inline unsigned long VC_SampleSpace(int type) {
	return 0;
}

static inline unsigned long VC_SampleLength(int type, void *sample) {
	return 0;
}

static inline unsigned long VC_WriteBytes(void *buffer, unsigned long length) {
	return length;
}

static inline void VC_VoiceSetVolume(unsigned char voice, unsigned short volume) {
}

static inline unsigned short VC_VoiceGetVolume(unsigned char voice) {
	return 0;
}

static inline void VC_VoiceSetFrequency(unsigned char voice, unsigned long frequency) {
}

static inline unsigned long VC_VoiceGetFrequency(unsigned char voice) {
	return 0;
}

static inline void VC_VoiceSetPanning(unsigned char voice, unsigned long panning) {
}

static inline unsigned long VC_VoiceGetPanning(unsigned char voice) {
	return 0;
}

static inline void VC_VoicePlay(unsigned char voice, short handle, unsigned long start, unsigned long size,
                                unsigned long loopStart, unsigned long loopEnd, unsigned short flags) {
}

static inline void VC_VoiceStop(unsigned char voice) {
}

static inline BOOL VC_VoiceStopped(unsigned char voice) {
	return 1;
}

static inline long VC_VoiceGetPosition(unsigned char voice) {
	return 0;
}

static inline unsigned long VC_VoiceRealVolume(unsigned char voice) {
	return 0;
}

#endif
