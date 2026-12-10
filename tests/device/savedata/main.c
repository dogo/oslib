// Saved data comes back as it was written: an autosave read back with an autoload, a second
// autosave of a different size replacing it, and an autoload of a save that doesn't exist
// failing. Writes and then removes ms0:/PSP/SAVEDATA/OSLTEST00RTTEST (autosave and autoload
// show no dialog).
#include <pspkernel.h>
#include <psputility.h>
#include <stdio.h>
#include <string.h>
#include <oslib/oslib.h>

PSP_MODULE_INFO("savedata", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define SAVEDIR "ms0:/PSP/SAVEDATA/OSLTEST00RTTEST"

static FILE *f;
static unsigned char written[3000], read[3000];

static void describe(struct oslSaveLoad *d, const char *name, void *data, int size) {
	memset(d, 0, sizeof(*d));
	strcpy(d->gameTitle, "OSLib test");
	strcpy(d->gameID, "OSLTEST00");
	strcpy(d->saveName, name);
	strcpy(d->savedataTitle, "savedata");
	strcpy(d->detail, "removed by the test");
	d->data = data;
	d->dataSize = size;
	d->dialogType = 2; // auto: no dialog
}

// Runs the dialog set up to its end; returns its result, or -1 if it never ended
static int run(void) {
	for (int frame = 0; frame < 1200 && oslGetSaveLoadType() != OSL_DIALOG_NONE; frame++) {
		oslStartDrawing();
		oslDrawSaveLoad();
		oslEndDrawing();
		oslEndFrame();
		oslSyncFrame();
		if (oslGetLoadSaveStatus() == PSP_UTILITY_DIALOG_NONE) {
			int result = oslSaveLoadGetResult();
			oslEndSaveLoadDialog();
			return result;
		}
	}
	return -1;
}

static int save(int size, int seed) {
	for (int i = 0; i < size; i++)
		written[i] = (unsigned char)(i * seed + seed);
	struct oslSaveLoad d;
	describe(&d, "RTTEST", written, size);
	oslInitSaveDialog(&d);
	return run();
}

static int load(const char *name, int size) {
	memset(read, 0, sizeof(read));
	struct oslSaveLoad d;
	describe(&d, name, read, size);
	oslInitAutoLoadDialog(&d);
	return run();
}

static void check(const char *what, int ok) {
	fprintf(f, "%-44s %s\n", what, ok ? "PASS" : "FAIL");
	fflush(f);
}

int main() {
	oslInit(0);
	oslInitGfx(OSL_PF_8888, 1);
	f = fopen("result.txt", "w");

	check("autosave 1000 bytes", save(1000, 7) == 0);
	check("autoload them back", load("RTTEST", 1000) == 0);
	check("...same bytes", memcmp(read, written, 1000) == 0);

	check("autosave 3000 other bytes over it", save(3000, 13) == 0);
	check("autoload them back", load("RTTEST", 3000) == 0);
	check("...same bytes", memcmp(read, written, 3000) == 0);

	int r = load("NOSUCH", 1000);
	fprintf(f, "autoload of a missing save -> 0x%08x\n", r);
	check("...fails", r != 0);

	sceIoRemove(SAVEDIR "/DATA.BIN");
	sceIoRemove(SAVEDIR "/PARAM.SFO");
	sceIoRmdir(SAVEDIR);
	SceIoStat st;
	check("save removed", sceIoGetstat(SAVEDIR, &st) < 0);
	fprintf(f, "DONE\n");
	fclose(f);
	sceKernelExitGame();
	return 0;
}
