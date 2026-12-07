#include "oslib.h"
#include "test.h"

#include <mikmod.h>
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>

void oslAudioCallback_DeleteSound_MOD(OSL_SOUND *s);
void oslSetModSampleRate(int freq, int stereo, int shift);

extern MDRIVER drv_psp;
OSL_AUDIO_VOICE osl_audioVoices[OSL_NUM_AUDIO_CHANNELS];
unsigned short md_mode, md_mixfreq;
int MikMod_critical, MikMod_errno;

static MODULE *loadedModule, *currentModule;
static int playerFrees, rawFrees, initCalls, registrations, loadErrors, failInit;
static unsigned char *mixer;
static atomic_int writing, overlap, starts, stops, waiters;
static atomic_int releaseWriter = 1;
static pthread_mutex_t interrupts = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t semaphore = PTHREAD_MUTEX_INITIALIZER;

unsigned int sceKernelCpuSuspendIntr(void) {
	pthread_mutex_lock(&interrupts);
	return 0;
}

void sceKernelCpuResumeIntr(unsigned int flags) {
	(void)flags;
	pthread_mutex_unlock(&interrupts);
}

SceUID sceKernelCreateSema(const char *name, int attr, int initial, int max, void *option) {
	CHECK(initial == 1 && max == 1);
	return 1;
}

int sceKernelDeleteSema(SceUID sema) {
	return 0;
}

int sceKernelWaitSema(SceUID sema, int count, unsigned int *timeout) {
	atomic_fetch_add(&waiters, 1);
	int result = pthread_mutex_lock(&semaphore);
	atomic_fetch_sub(&waiters, 1);
	return result;
}

int sceKernelSignalSema(SceUID sema, int count) {
	return pthread_mutex_unlock(&semaphore);
}

void MikMod_RegisterAllLoaders(void) {
}

void MikMod_RegisterDriver(MDRIVER *driver) {
	CHECK(driver == &drv_psp);
	registrations++;
}

int MikMod_Init(const char *options) {
	initCalls++;
	return failInit ? 1 : drv_psp.init();
}

int VC_PlayStart(void) {
	if (writing)
		overlap++;
	mixer = malloc(16);
	if (!mixer)
		return 1;
	memset(mixer, 0x5a, 16);
	starts++;
	return 0;
}

void VC_PlayStop(void) {
	if (writing)
		overlap++;
	free(mixer);
	mixer = NULL;
	stops++;
}

unsigned long VC_WriteBytes(void *buffer, unsigned long length) {
	unsigned char *samples = mixer;
	writing = 1;
	while (!releaseWriter)
		usleep(1000);
	memset(buffer, samples[0], length);
	writing = 0;
	return length;
}

void Player_Start(MODULE *module) {
	currentModule = module;
	drv_psp.playStart();
}

void Player_Stop(void) {
	if (currentModule) {
		drv_psp.playStop();
		currentModule = NULL;
	}
}

void Player_SetPosition(unsigned short position) {
}

BOOL Player_Active(void) {
	return currentModule != NULL;
}

MODULE *Player_Load(const char *filename, int maxVoices, BOOL curious) {
	MODULE *module = malloc(sizeof(*module));
	if (module) {
		module->samples = malloc(16);
		if (!module->samples) {
			free(module);
			return NULL;
		}
	}
	loadedModule = module;
	return module;
}

void Player_Free(MODULE *module) {
	CHECK(module != currentModule);
	playerFrees++;
	free(module->samples);
	free(module);
}

void MikMod_free(void *ptr) {
	rawFrees++;
	free(ptr);
}

void oslHandleLoadNoFailError(const char *filename) {
	loadErrors++;
}

void oslDebug(const char *format, ...) {
}

static OSL_SOUND *loadMod(void) {
	OSL_SOUND *sound = oslLoadSoundFileMOD("test.mod", OSL_FMT_NONE);
	if (!sound)
		abort();
	return sound;
}

static void deleteMod(OSL_SOUND *sound) {
	sound->deleteSound(sound);
	free(sound);
}

static void initFailureAndDelete(void) {
	failInit = 1;
	OSL_SOUND *failed = oslLoadSoundFileMOD("test.mod", OSL_FMT_NONE);
	CHECK(failed == NULL);
	if (failed)
		deleteMod(failed);
	CHECK_EQ(loadErrors, 1);
	CHECK_EQ(initCalls, 1);
	failInit = 0;

	OSL_SOUND *sound = loadMod();
	CHECK_EQ(initCalls, 2);
	CHECK_EQ(registrations, 1);
	CHECK(sound->data == loadedModule);
	sound->deleteSound(sound);
	CHECK(sound->data == NULL);
	if (sound->data == NULL) {
		oslAudioCallback_DeleteSound_MOD(sound);
		oslAudioCallback_DeleteSound_MOD(NULL);
	}
	CHECK_EQ(playerFrees, 1);
	CHECK_EQ(rawFrees, 0);
	free(sound);
}

static void *runMixer(void *arg) {
	OSL_SOUND *sound = arg;
	unsigned char buf[64];
	int active = sound->audioCallback(0, buf, sizeof(buf) / 4);
	CHECK_EQ(active, 1);
	CHECK_EQ(buf[0], 0x5a);
	return NULL;
}

static void *stopMod(void *arg) {
	OSL_SOUND *sound = arg;
	sound->stopSound(sound);
	return NULL;
}

static void *replayMod(void *arg) {
	OSL_SOUND *sound = arg;
	sound->playSound(sound);
	return NULL;
}

static void *setRate(void *arg) {
	oslSetModSampleRate(22050, 1, 0);
	return NULL;
}

static void whileMixing(int replay) {
	OSL_SOUND *sound = loadMod();
	osl_audioVoices[0].sound = sound;
	sound->playSound(sound);
	int initialStarts = starts, initialStops = stops;
	releaseWriter = 0;

	pthread_t writer, control, rate;
	CHECK_EQ(pthread_create(&writer, NULL, runMixer, sound), 0);
	while (!writing)
		usleep(1000);
	CHECK_EQ(pthread_create(&control, NULL, replay ? replayMod : stopMod, sound), 0);
	if (replay)
		CHECK_EQ(pthread_create(&rate, NULL, setRate, NULL), 0);
	for (int ms = 0; ms < 1000 && waiters < 1 + replay && !overlap; ms++)
		usleep(1000);
	CHECK_EQ(waiters, 1 + replay);
	CHECK_EQ(starts, initialStarts);
	CHECK_EQ(stops, initialStops);
	CHECK_EQ(overlap, 0);

	releaseWriter = 1;
	CHECK_EQ(pthread_join(writer, NULL), 0);
	CHECK_EQ(pthread_join(control, NULL), 0);
	CHECK_EQ(stops, initialStops + 1);
	CHECK_EQ(starts, initialStarts + replay);
	if (replay) {
		CHECK_EQ(pthread_join(rate, NULL), 0);
		unsigned char buf[64];
		CHECK_EQ(sound->audioCallback(0, buf, sizeof(buf) / 4), 1);
		CHECK_EQ(md_mixfreq, 22050);
	}
	osl_audioVoices[0].sound = NULL;
	deleteMod(sound);
}

static void secondModTakesOver(void) {
	OSL_SOUND *first = loadMod(), *second = loadMod();
	osl_audioVoices[0].sound = first;
	osl_audioVoices[1].sound = second;
	first->playSound(first);
	second->playSound(second);
	unsigned char buf[64];
	memset(buf, 0xff, sizeof(buf));
	CHECK_EQ(first->audioCallback(0, buf, sizeof(buf) / 4), 0);
	for (size_t i = 0; i < sizeof(buf); i++)
		CHECK_EQ(buf[i], 0);

	first->stopSound(first);
	deleteMod(first);
	CHECK_EQ(second->audioCallback(1, buf, sizeof(buf) / 4), 1);
	CHECK_EQ(buf[0], 0x5a);
	deleteMod(second);
	osl_audioVoices[0].sound = osl_audioVoices[1].sound = NULL;
	CHECK(mixer == NULL);
}

int main(int argc, char **argv) {
	alarm(10);
	const char *only = argc > 1 ? argv[1] : "";
	if (!*only || !strcmp(only, "init")) initFailureAndDelete();
	if (!*only || !strcmp(only, "stop")) whileMixing(0);
	if (!*only || !strcmp(only, "replay")) whileMixing(1);
	if (!*only || !strcmp(only, "takeover")) secondModTakesOver();
	return TEST_RESULT();
}
