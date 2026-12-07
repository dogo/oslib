#include "oslib.h"
#include "test.h"

#include <pspaudiocodec.h>

// media.c's non-static audio callbacks
int oslAudioCallback_AudioCallback_MP3(unsigned int i, void *buf, unsigned int length);
int oslAudioCallback_AudioCallback_AT3(unsigned int i, void *buf, unsigned int length);

int GetID3TagSize(char *fname);
int SeekNextFrameMP3(VIRTUAL_FILE *fd);

OSL_AUDIO_VOICE osl_audioVoices[OSL_NUM_AUDIO_CHANNELS];
int osl_suspendNumber;

void oslHandleLoadNoFailError(const char *filename) {
	(void)filename;
}

// audio.c isn't built here
int oslAudioSetSoundFilename(OSL_SOUND *s, const char *filename) {
	snprintf(s->filename, sizeof(s->filename), "%s", filename);
	return 1;
}

int sceKernelDevkitVersion(void) {
	return 0;
}

SceUID sceKernelLoadModule(const char *path, int flags, SceKernelLMOption *option) {
	(void)path; (void)flags; (void)option;
	return -1;
}

int sceKernelStartModule(SceUID modid, SceSize argsize, void *argp, int *status, void *option) {
	(void)modid; (void)argsize; (void)argp; (void)status; (void)option;
	return -1;
}

int sceUtilityLoadAvModule(int module) {
	(void)module;
	return 0;
}

// Fake Media Engine: records the start and size of every frame handed to the decoder
#define MAX_DECODES 32
static int decodes, edramReleases;
static unsigned char decodedHead[MAX_DECODES][2];
static unsigned long decodedSize[MAX_DECODES];

int sceAudiocodecCheckNeedMem(unsigned long *buf, int type) {
	(void)buf; (void)type;
	return 0;
}

int sceAudiocodecGetEDRAM(unsigned long *buf, int type) {
	(void)buf; (void)type;
	return 0;
}

int sceAudiocodecInit(unsigned long *buf, int type) {
	(void)buf; (void)type;
	return 0;
}

int sceAudiocodecDecode(unsigned long *buf, int type) {
	(void)type;
	if (decodes < MAX_DECODES) {
		memcpy(decodedHead[decodes], (void *)buf[6], 2);
		decodedSize[decodes] = buf[7];
	}
	decodes++;
	return 0;
}

int sceAudiocodecReleaseEDRAM(unsigned long *buf) {
	// The ME reads the codec context on release: it must not be freed yet
	volatile unsigned long touch = buf[0];
	(void)touch;
	edramReleases++;
	return 0;
}

static void writeFile(const char *path, const void *data, size_t size) {
	FILE *f = fopen(path, "wb");
	fwrite(data, 1, size, f);
	fclose(f);
}

static void id3TagSizes(void) {
	char path[] = "test_media_id3.bin";
	unsigned char header[10] = { 'I', 'D', '3', 4, 0, 0, 0, 0, 1, 2 };

	remove(path);
	CHECK_EQ(GetID3TagSize(path), 0);
	writeFile(path, header, 0);
	CHECK_EQ(GetID3TagSize(path), 0);
	writeFile(path, header, 3);
	CHECK_EQ(GetID3TagSize(path), 0);
	writeFile(path, header, sizeof(header));
	CHECK_EQ(GetID3TagSize(path), 140);
	header[5] = 0x10;
	writeFile(path, header, sizeof(header));
	CHECK_EQ(GetID3TagSize(path), 150);
	remove(path);

	OSL_VIRTUALFILENAME files[] = {
		{ path, header, sizeof(header), &VF_MEMORY },
		{ "short_id3", header, 9, &VF_MEMORY }
	};
	oslAddVirtualFileList(files, 2);
	CHECK_EQ(GetID3TagSize(path), 150);
	CHECK_EQ(GetID3TagSize("short_id3"), 0);
	memcpy(header, "ea3", 3);
	memset(header + 6, 0xff, 4);
	CHECK_EQ(GetID3TagSize(path), 0x10000013);
	memcpy(header, "EA3", 3);
	header[5] = 0;
	memset(header + 6, 0x80, 4);
	CHECK_EQ(GetID3TagSize(path), 10);
	oslRemoveVirtualFileList(files, 2);

	memcpy(header, "ID3", 3);
	writeFile(path, header, sizeof(header));
	CHECK_EQ(GetID3TagSize(path), 10);
	remove(path);
	CHECK_EQ(GetID3TagSize(NULL), 0);
}

static void checkFrameOffset(unsigned char *data, int size, int start, int expected) {
	VIRTUAL_FILE *fd = VirtualFileOpen(data, size, VF_MEMORY, VF_O_READ);
	CHECK(fd != NULL);
	if (fd) {
		VirtualFileSeek(fd, start, PSP_SEEK_SET);
		CHECK_EQ(SeekNextFrameMP3(fd), expected);
		if (expected >= 0) {
			CHECK_EQ(VirtualFileTell(fd), expected);
		}
		VirtualFileClose(fd);
	}
}

static void mp3SkipsTagSyncs(void) {
	static const unsigned char sync[] = { 0xff, 0xfb, 0x90, 0 };
	unsigned char tag[34] = { 'I', 'D', '3', 4, 0, 0x10, 0x80, 0x80, 0x80, 0x8a };
	memcpy(tag + 10, sync, sizeof(sync));
	memcpy(tag + 20, sync, sizeof(sync));
	memcpy(tag + 30, sync, sizeof(sync));
	checkFrameOffset(tag, sizeof(tag), 0, 30);

	memcpy(tag, "ea3", 3);
	tag[5] = 0;
	memcpy(tag + 20, sync, sizeof(sync));
	checkFrameOffset(tag, sizeof(tag), 0, 20);
}

static void mp3SkipsEa3FromHeaderStart(void) {
	enum { START = 12, HEADER_SIZE = 96 };
	unsigned char oma[2048] = { 0 };
	memcpy(oma + START, "EA3\x01\x00\x60", 6);
	memcpy(oma + START + 20, "\xff\xfb\x90\x00", 4);
	memcpy(oma + START + HEADER_SIZE, "\xff\xfb\x90\x00", 4);
	checkFrameOffset(oma, sizeof(oma), START, START + HEADER_SIZE);

	oma[START + 5] = 0;
	checkFrameOffset(oma, sizeof(oma), START, -1);
}

static void mp3HandlesShortReads(void) {
	unsigned char id3[] = { 'I', 'D', '3', 4, 0 };
	unsigned char ea3[] = { 'E', 'A', '3', 0, 0 };
	unsigned char frame[] = { 0xff, 0xfb, 0x90, 0 };
	for (int size = 0; size <= 2; size++) {
		checkFrameOffset(id3, size, 0, -1);
	}
	checkFrameOffset(id3, sizeof(id3), 0, -1);
	checkFrameOffset(ea3, sizeof(ea3), 0, -1);
	checkFrameOffset(frame, sizeof(frame), 0, 0);
	CHECK_EQ(SeekNextFrameMP3(NULL), -1);
}

static void put16(unsigned char *p, unsigned v) {
	p[0] = v & 0xff;
	p[1] = v >> 8;
}

static void put32(unsigned char *p, unsigned long v) {
	put16(p, v & 0xffff);
	put16(p + 2, v >> 16);
}

#define MP3_FRAME_SIZE 417 // MPEG1 layer III, 128 kbps, 44.1 kHz, no padding
#define MP3_FRAMES 4

static void mp3DecodesEvery44kLayer3Frame(void) {
	static unsigned char mp3[MP3_FRAMES * MP3_FRAME_SIZE + 16];
	size_t len = 0;
	for (int i = 0; i < MP3_FRAMES; i++) {
		if (i == 2) {
			// A layer II header between frames: a sync the decoder must not be fed
			static const unsigned char junk[16] = { 0xff, 0xfd, 0x90, 0x00 };
			memcpy(mp3 + len, junk, sizeof(junk));
			len += sizeof(junk);
		}
		unsigned char *frame = mp3 + len;
		memset(frame, 0, MP3_FRAME_SIZE);
		frame[0] = 0xff;
		frame[1] = 0xfb; // MPEG1, layer III, no CRC
		frame[2] = 0x90; // 128 kbps, 44.1 kHz (samplerate index 0)
		len += MP3_FRAME_SIZE;
	}
	const char *path = "test_media.mp3";
	writeFile(path, mp3, len);

	decodes = edramReleases = 0;
	OSL_SOUND *s = oslLoadSoundFileMP3(path, OSL_FMT_STREAM);
	CHECK(s != NULL);
	if (!s) return;
	CHECK_EQ(s->numSamples, 1152);

	osl_audioVoices[0].data = s->data;
	s->playSound(s);
	static short out[1152 * 2];
	for (int guard = 0; guard < MAX_DECODES && oslAudioCallback_AudioCallback_MP3(0, out, 1152); guard++)
		;

	CHECK_EQ(decodes, MP3_FRAMES);
	for (int i = 0; i < decodes && i < MAX_DECODES; i++) {
		CHECK_EQ(decodedHead[i][0], 0xff);
		CHECK_EQ(decodedHead[i][1], 0xfb);
		CHECK_EQ(decodedSize[i], MP3_FRAME_SIZE);
	}

	s->deleteSound(s);
	CHECK_EQ(edramReleases, 1);
	free(s);
	remove(path);
}

#define AT3_ALIGN 0xC0
#define AT3_BLOCKS 3
#define AT3_DATA_START 48 // RIFF(12) + "fmt "(8 + 20) + "data"(8)

static void at3LifecycleStaysInsideItsInfo(void) {
	static unsigned char at3[AT3_DATA_START + AT3_BLOCKS * AT3_ALIGN];
	memcpy(at3, "RIFF", 4);
	put32(at3 + 4, sizeof(at3) - 8);
	memcpy(at3 + 8, "WAVEfmt ", 8);
	put32(at3 + 16, 20);
	put16(at3 + 20, 0x270); // ATRAC3
	put16(at3 + 22, 2);
	put32(at3 + 24, 44100);
	put16(at3 + 32, AT3_ALIGN);
	memcpy(at3 + 40, "data", 4);
	put32(at3 + 44, AT3_BLOCKS * AT3_ALIGN);
	const char *path = "test_media.at3";
	writeFile(path, at3, sizeof(at3));

	decodes = edramReleases = 0;
	OSL_SOUND *s = oslLoadSoundFileAT3(path, OSL_FMT_STREAM);
	CHECK(s != NULL);
	if (!s) return;
	CHECK_EQ(s->numSamples, 1024);

	osl_audioVoices[0].data = s->data;
	s->playSound(s);
	static short out[1024 * 2];
	CHECK(oslAudioCallback_AudioCallback_AT3(0, out, 1024));
	CHECK_EQ(decodes, 1);

	s->stopSound(s);
	CHECK_EQ(VirtualFileTell(s->standBySound(s)), AT3_DATA_START);

	s->deleteSound(s);
	CHECK_EQ(edramReleases, 1);
	free(s);
	remove(path);
}

// The sync scan must not read past its buffer when the last byte is 0xff
static void mp3WithoutSyncEnds(void) {
	static unsigned char mp3[1024];
	mp3[sizeof(mp3) - 1] = 0xff;
	const char *path = "test_media_nosync.mp3";
	writeFile(path, mp3, sizeof(mp3));

	OSL_SOUND *s = oslLoadSoundFileMP3(path, OSL_FMT_STREAM);
	CHECK(s != NULL);
	if (!s) return;
	osl_audioVoices[0].data = s->data;
	s->playSound(s);
	static short out[1152 * 2];
	CHECK_EQ(oslAudioCallback_AudioCallback_MP3(0, out, 1152), 0); // no frame: end of sound
	s->deleteSound(s);
	free(s);
	remove(path);
}

// A block bigger than the ATRAC3 input buffer (0x180) must be rejected, not read into it
static void at3BlockLargerThanBufferIsRejected(void) {
	enum { ALIGN = 0x200 };
	static unsigned char at3[AT3_DATA_START + ALIGN];
	memcpy(at3, "RIFF", 4);
	put32(at3 + 4, sizeof(at3) - 8);
	memcpy(at3 + 8, "WAVEfmt ", 8);
	put32(at3 + 16, 20);
	put16(at3 + 20, 0x270); // ATRAC3
	put16(at3 + 22, 2);
	put32(at3 + 24, 44100);
	put16(at3 + 32, ALIGN);
	memcpy(at3 + 40, "data", 4);
	put32(at3 + 44, ALIGN);
	const char *path = "test_media_bigblock.at3";
	writeFile(path, at3, sizeof(at3));

	OSL_SOUND *s = oslLoadSoundFileAT3(path, OSL_FMT_STREAM);
	CHECK(s == NULL);
	if (s) {
		osl_audioVoices[0].data = s->data;
		s->playSound(s);
		static short out[1024 * 2];
		oslAudioCallback_AudioCallback_AT3(0, out, 1024);
		s->deleteSound(s);
		free(s);
	}
	remove(path);
}

static void mp3ClearsOutputOnEofAndMpeg2Tail(void) {
	// MPEG-2 layer III, 64 kbps, 22050 Hz, no padding: frame_size = 72000 * 64 / 22050 = 208
	enum { MPEG2_FRAME_SIZE = 208 };
	unsigned char mp3[MPEG2_FRAME_SIZE];
	memset(mp3, 0, sizeof(mp3));
	mp3[0] = 0xff;
	mp3[1] = 0xf3; // MPEG-2 (version 2), layer III, no CRC
	mp3[2] = 0x80; // bitrate index 8 (64 kbps in v2), samplerate index 0 (22050 Hz)
	const char *path = "test_media_mpeg2.mp3";
	writeFile(path, mp3, sizeof(mp3));

	decodes = edramReleases = 0;
	OSL_SOUND *s = oslLoadSoundFileMP3(path, OSL_FMT_STREAM);
	CHECK(s != NULL);
	if (s) {
		osl_audioVoices[0].data = s->data;
		s->playSound(s);
		static short out[1152 * 2];
		memset(out, 0x55, sizeof(out));
		// Decode 1 MPEG-2 frame (576 samples) into a 1152-sample buffer: tail [576..1151] must be zeroed
		CHECK_EQ(oslAudioCallback_AudioCallback_MP3(0, out, 1152), 1);
		CHECK_EQ(decodes, 1);
		for (int i = 576 * 2; i < 1152 * 2; i++) {
			CHECK_EQ(out[i], 0);
		}
		// Next call hits EOF: entire output buffer must be zeroed
		memset(out, 0x55, sizeof(out));
		CHECK_EQ(oslAudioCallback_AudioCallback_MP3(0, out, 1152), 0);
		for (int i = 0; i < 1152 * 2; i++) {
			CHECK_EQ(out[i], 0);
		}
		s->deleteSound(s);
		free(s);
	}
	remove(path);
}

static void at3StopsAtDataSizeAndRejectsHugeChunks(void) {
	// Build a valid 2-block AT3 followed by a trailing LIST chunk of 2 * AT3_ALIGN bytes
	enum { BLOCKS = 2, TRAIL = 2 * AT3_ALIGN };
	static unsigned char at3[AT3_DATA_START + BLOCKS * AT3_ALIGN + TRAIL];
	memset(at3, 0, sizeof(at3));
	memcpy(at3, "RIFF", 4);
	put32(at3 + 4, sizeof(at3) - 8);
	memcpy(at3 + 8, "WAVEfmt ", 8);
	put32(at3 + 16, 20);
	put16(at3 + 20, 0x270); // ATRAC3
	put16(at3 + 22, 2);
	put32(at3 + 24, 44100);
	put16(at3 + 32, AT3_ALIGN);
	memcpy(at3 + 40, "data", 4);
	put32(at3 + 44, BLOCKS * AT3_ALIGN);
	memcpy(at3 + AT3_DATA_START + BLOCKS * AT3_ALIGN, "LIST", 4);
	const char *path = "test_media_trail.at3";
	writeFile(path, at3, sizeof(at3));

	decodes = edramReleases = 0;
	OSL_SOUND *s = oslLoadSoundFileAT3(path, OSL_FMT_STREAM);
	CHECK(s != NULL);
	if (s) {
		osl_audioVoices[0].data = s->data;
		s->playSound(s);
		static short out[1024 * 2];
		CHECK_EQ(oslAudioCallback_AudioCallback_AT3(0, out, 1024), 1);
		CHECK_EQ(oslAudioCallback_AudioCallback_AT3(0, out, 1024), 1);
		// 3rd call must hit end of data chunk (NOT read LIST) and zero output buffer
		memset(out, 0x55, sizeof(out));
		CHECK_EQ(oslAudioCallback_AudioCallback_AT3(0, out, 1024), 0);
		CHECK_EQ(decodes, BLOCKS);
		for (int i = 0; i < 1024 * 2; i++) {
			CHECK_EQ(out[i], 0);
		}
		// After stop/replay, must decode the 2 blocks again
		s->playSound(s);
		CHECK_EQ(oslAudioCallback_AudioCallback_AT3(0, out, 1024), 1);
		CHECK_EQ(oslAudioCallback_AudioCallback_AT3(0, out, 1024), 1);
		CHECK_EQ(oslAudioCallback_AudioCallback_AT3(0, out, 1024), 0);
		CHECK_EQ(decodes, BLOCKS * 2);
		s->deleteSound(s);
		free(s);
	}
	remove(path);

	// Pre-data chunk with unsigned size > INT_MAX must be rejected cleanly (no negative seek)
	static unsigned char huge[AT3_DATA_START + 8];
	memset(huge, 0, sizeof(huge));
	memcpy(huge, "RIFF", 4);
	put32(huge + 4, sizeof(huge) - 8);
	memcpy(huge + 8, "WAVEfmt ", 8);
	put32(huge + 16, 20);
	put16(huge + 20, 0x270);
	put16(huge + 22, 2);
	put32(huge + 24, 44100);
	put16(huge + 32, AT3_ALIGN);
	memcpy(huge + 40, "JUNK", 4);
	put32(huge + 44, 0x80000000u);
	const char *hugePath = "test_media_huge.at3";
	writeFile(hugePath, huge, sizeof(huge));
	CHECK(oslLoadSoundFileAT3(hugePath, OSL_FMT_STREAM) == NULL);
	remove(hugePath);
}

int main(void) {
	VirtualFileInit();
	mp3SkipsTagSyncs();
	mp3SkipsEa3FromHeaderStart();
	mp3HandlesShortReads();
	id3TagSizes();
	mp3DecodesEvery44kLayer3Frame();
	at3LifecycleStaysInsideItsInfo();
	mp3WithoutSyncEnds();
	at3BlockLargerThanBufferIsRejected();
	mp3ClearsOutputOnEofAndMpeg2Tail();
	at3StopsAtDataSizeAndRejectsHugeChunks();
	return TEST_RESULT();
}
