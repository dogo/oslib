#include "oslib.h"
#include "test.h"

#include <mikmod.h>

void oslAudioCallback_DeleteSound_MOD(OSL_SOUND *s);

unsigned short md_mode, md_mixfreq;
int MikMod_critical, MikMod_errno;

static MODULE *loadedModule;
static int playerFrees, rawFrees;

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
	CHECK(module == loadedModule);
	playerFrees++;
	free(module->samples);
	free(module);
}

void MikMod_free(void *ptr) {
	rawFrees++;
	free(ptr);
}

void oslHandleLoadNoFailError(const char *filename) {
	CHECK(0);
}

void oslDebug(const char *format, ...) {
}

int main(void) {
	OSL_SOUND *sound = oslLoadSoundFileMOD("test.mod", OSL_FMT_NONE);
	CHECK(sound != NULL);
	if (sound) {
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
	return TEST_RESULT();
}
