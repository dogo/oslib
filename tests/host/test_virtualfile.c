#include "oslib.h"
#include "test.h"

static VIRTUAL_FILE *openMem(void *data, int size, int mode) {
	return VirtualFileOpen(data, size, VF_MEMORY, mode);
}

static void readClampsAtEnd(void) {
	char data[] = "abcdef", buf[16] = { 0 };
	VIRTUAL_FILE *f = openMem(data, 6, VF_O_READ);
	CHECK_EQ(VirtualFileRead(buf, 1, 4, f), 4);
	CHECK_EQ(VirtualFileRead(buf, 1, 4, f), 2);
	CHECK(VirtualFileEof(f));
	CHECK_EQ(VirtualFileRead(buf, 1, 4, f), 0);
	VirtualFileClose(f);
}

static void readReturnsBytesNotItems(void) {
	char data[12] = { 0 }, buf[12];
	VIRTUAL_FILE *f = openMem(data, 12, VF_O_READ);
	CHECK_EQ(VirtualFileRead(buf, 4, 3, f), 12);
	VirtualFileClose(f);
}

static void seekClampsToBounds(void) {
	char data[10];
	VIRTUAL_FILE *f = openMem(data, 10, VF_O_READ);
	VirtualFileSeek(f, 4, SEEK_SET);
	CHECK_EQ(VirtualFileTell(f), 4);
	VirtualFileSeek(f, -2, SEEK_CUR);
	CHECK_EQ(VirtualFileTell(f), 2);
	VirtualFileSeek(f, -3, SEEK_END);
	CHECK_EQ(VirtualFileTell(f), 7);
	VirtualFileSeek(f, 100, SEEK_SET);
	CHECK_EQ(VirtualFileTell(f), 10);
	VirtualFileSeek(f, -100, SEEK_CUR);
	CHECK_EQ(VirtualFileTell(f), 0);
	VirtualFileClose(f);
}

static void writeRespectsModeAndSize(void) {
	char data[4] = { 0 };
	VIRTUAL_FILE *ro = openMem(data, 4, VF_O_READ);
	CHECK_EQ(VirtualFileWrite("xy", 1, 2, ro), 0);
	VirtualFileClose(ro);

	VIRTUAL_FILE *rw = openMem(data, 4, VF_O_READWRITE);
	CHECK_EQ(VirtualFileWrite("123456", 1, 6, rw), 4);
	CHECK(memcmp(data, "1234", 4) == 0);
	VirtualFileClose(rw);
}

static void getsSplitsLinesAndEndings(void) {
	char data[] = "first\nsecond\r\nthird";
	char line[32];
	VIRTUAL_FILE *f = openMem(data, sizeof(data) - 1, VF_O_READ);
	CHECK(strcmp(VirtualFileGets(line, sizeof(line), f), "first") == 0);
	CHECK(strcmp(VirtualFileGets(line, sizeof(line), f), "second") == 0);
	CHECK(strcmp(VirtualFileGets(line, sizeof(line), f), "third") == 0);
	CHECK(VirtualFileGets(line, sizeof(line), f) == NULL);
	VirtualFileClose(f);
}

static void getsLineLongerThanInternalBlock(void) {
	char data[] = "0123456789abcdefghijklmnop\nnext";
	char line[64];
	VIRTUAL_FILE *f = openMem(data, sizeof(data) - 1, VF_O_READ);
	CHECK(strcmp(VirtualFileGets(line, sizeof(line), f), "0123456789abcdefghijklmnop") == 0);
	CHECK(strcmp(VirtualFileGets(line, sizeof(line), f), "next") == 0);
	VirtualFileClose(f);
}

static void virtualFilenameListResolvesByName(void) {
	static char blob[] = "hello";
	OSL_VIRTUALFILENAME list[] = { { "ram:/hello.txt", blob, 5, &VF_MEMORY } };
	char buf[8] = { 0 };
	CHECK(oslAddVirtualFileList(list, 1));
	VIRTUAL_FILE *f = VirtualFileOpen((void *)"ram:/hello.txt", 0, VF_AUTO, VF_O_READ);
	CHECK(f != NULL);
	if (f) {
		CHECK_EQ(VirtualFileRead(buf, 1, 8, f), 5);
		CHECK(strcmp(buf, "hello") == 0);
		VirtualFileClose(f);
	}
	oslRemoveVirtualFileList(list, 1);
}

static void openRejectsOutOfRangeType(void) {
	char data[] = "abc";
	CHECK(VirtualFileOpen(data, 3, VirtualFileSourcesNb, VF_O_READ) == NULL);
	CHECK(VirtualFileOpen(data, 3, VF_MAX_SOURCES, VF_O_READ) == NULL);
	CHECK(VirtualFileOpen(data, 3, 65536, VF_O_READ) == NULL);
}

static void closeHandlesNullAndStaleFd(void) {
	CHECK_EQ(VirtualFileClose(NULL), 0);

	// Simulate a stale PSP file descriptor invalidated by standby
	char tmpl[] = "/tmp/osl_vf_close_XXXXXX";
	int tmpfd = mkstemp(tmpl);
	CHECK(tmpfd >= 0);
	if (tmpfd >= 0) {
		close(tmpfd);
		VIRTUAL_FILE *f = VirtualFileOpen(tmpl, 0, VF_FILE, VF_O_READ);
		CHECK(f != NULL);
		if (f) {
			close((int)(intptr_t)f->ioPtr);
			// Underlying close fails (returns 0), but f must still be freed
			CHECK_EQ(VirtualFileClose(f), 0);
		}
		unlink(tmpl);
	}
}

static void getsHandlesBoundsAndBlockBoundaryCr(void) {
	char data[] = "0123456789abcde\r";
	char line[32];
	VIRTUAL_FILE *f = openMem(data, sizeof(data) - 1, VF_O_READ);
	CHECK(VirtualFileGets(line, 0, f) == NULL);
	CHECK(VirtualFileGets(line, -4, f) == NULL);
	CHECK(VirtualFileGets(line, 1, f) == line);
	CHECK_EQ(line[0], '\0');

	// '\r' at index 15 (chunk boundary) followed by EOF must not emit a phantom empty line,
	// and EOF with 0 bytes read must leave the caller's buffer unchanged (like fgets)
	char *r1 = VirtualFileGets(line, sizeof(line), f);
	CHECK(r1 != NULL && strcmp(r1, "0123456789abcde") == 0);
	CHECK(VirtualFileGets(line, sizeof(line), f) == NULL);
	CHECK(strcmp(line, "0123456789abcde") == 0);
	VirtualFileClose(f);

	// CRLF split across the 16-byte chunk boundary
	char crlf[] = "0123456789abcde\r\nnext";
	f = openMem(crlf, sizeof(crlf) - 1, VF_O_READ);
	r1 = VirtualFileGets(line, sizeof(line), f);
	CHECK(r1 != NULL && strcmp(r1, "0123456789abcde") == 0);
	char *r2 = VirtualFileGets(line, sizeof(line), f);
	CHECK(r2 != NULL && strcmp(r2, "next") == 0);
	CHECK(VirtualFileGets(line, sizeof(line), f) == NULL);
	VirtualFileClose(f);

	// Lone '\r' at chunk boundary followed by another character
	char crNext[] = "0123456789abcde\rnext";
	f = openMem(crNext, sizeof(crNext) - 1, VF_O_READ);
	r1 = VirtualFileGets(line, sizeof(line), f);
	CHECK(r1 != NULL && strcmp(r1, "0123456789abcde") == 0);
	r2 = VirtualFileGets(line, sizeof(line), f);
	CHECK(r2 != NULL && strcmp(r2, "next") == 0);
	CHECK(VirtualFileGets(line, sizeof(line), f) == NULL);
	VirtualFileClose(f);

	// Small maxLen splits a long line without overflowing
	char smallBuf[4];
	char longLine[] = "abcdef\n";
	f = openMem(longLine, sizeof(longLine) - 1, VF_O_READ);
	CHECK(strcmp(VirtualFileGets(smallBuf, sizeof(smallBuf), f), "abc") == 0);
	CHECK(strcmp(VirtualFileGets(smallBuf, sizeof(smallBuf), f), "def") == 0);
	CHECK(strcmp(VirtualFileGets(smallBuf, sizeof(smallBuf), f), "") == 0);
	CHECK(VirtualFileGets(smallBuf, sizeof(smallBuf), f) == NULL);
	VirtualFileClose(f);
}

static void fileIoErrorsAreHandledSafely(void) {
	char tmpl[] = "/tmp/osl_vf_ioerr_XXXXXX";
	int tmpfd = mkstemp(tmpl);
	CHECK(tmpfd >= 0);
	if (tmpfd < 0)
		return;
	CHECK_EQ(write(tmpfd, "hello\n", 6), 6);
	close(tmpfd);

	VIRTUAL_FILE *f = VirtualFileOpen(tmpl, 0, VF_FILE, VF_O_READ);
	CHECK(f != NULL);
	if (f) {
		// Invalidate fd so sceIoRead returns -1
		close((int)(intptr_t)f->ioPtr);

		// Heap buffer so ASan catches any str[-1] underflow in vfsMemGets
		char *line = (char *)malloc(32);
		CHECK(VirtualFileGets(line, 32, f) == NULL);
		free(line);

		// Negative readSize in vfsFileRead must still mark EOF
		CHECK(VirtualFileEof(f));

		// oslReadEntireFileToMemory must fail cleanly instead of returning a negative size
		int fileSize = 123;
		void *entire = oslReadEntireFileToMemory(f, &fileSize);
		CHECK(entire == NULL);
		free(entire);

		VirtualFileClose(f);
	}
	unlink(tmpl);
}

static void removeVirtualFileListRemovesAdjacentDuplicates(void) {
	static char blob[] = "dup";
	OSL_VIRTUALFILENAME list[] = { { "ram:/dup.txt", blob, 3, &VF_MEMORY } };
	int before = osl_virtualFileListNumber;
	CHECK(oslAddVirtualFileList(list, 1));
	CHECK(oslAddVirtualFileList(list, 1));
	oslRemoveVirtualFileList(list, 1);
	CHECK_EQ(osl_virtualFileListNumber, before);

	// Removing an entry via a pointer into osl_virtualFileList (e.g. from oslFindFileInVirtualFilenameList)
	// must not delete unrelated entries shifted into that slot
	static char blobA[] = "a", blobB[] = "b", blobC[] = "c";
	OSL_VIRTUALFILENAME entries[] = {
		{ "ram:/a.txt", blobA, 1, &VF_MEMORY },
		{ "ram:/b.txt", blobB, 1, &VF_MEMORY },
		{ "ram:/c.txt", blobC, 1, &VF_MEMORY },
	};
	CHECK(oslAddVirtualFileList(entries, 3));
	OSL_VIRTUALFILENAME *found = oslFindFileInVirtualFilenameList("ram:/a.txt", VF_AUTO);
	CHECK(found != NULL);
	if (found)
		oslRemoveVirtualFileList(found, 1);
	CHECK_EQ(osl_virtualFileListNumber, before + 2);
	CHECK(oslFindFileInVirtualFilenameList("ram:/a.txt", VF_AUTO) == NULL);
	CHECK(oslFindFileInVirtualFilenameList("ram:/b.txt", VF_AUTO) != NULL);
	CHECK(oslFindFileInVirtualFilenameList("ram:/c.txt", VF_AUTO) != NULL);
	oslRemoveVirtualFileList(entries + 1, 2);
	CHECK_EQ(osl_virtualFileListNumber, before);
}

int main(int argc, char **argv) {
	const char *only = (argc > 1) ? argv[1] : NULL;
	VirtualFileInit();
	// Re-init must not leak or corrupt the virtual file list
	VirtualFileInit();
	if (!only || !strcmp(only, "basic")) {
		readClampsAtEnd();
		readReturnsBytesNotItems();
		seekClampsToBounds();
		writeRespectsModeAndSize();
		getsSplitsLinesAndEndings();
		getsLineLongerThanInternalBlock();
		virtualFilenameListResolvesByName();
	}
	if (!only || !strcmp(only, "open"))
		openRejectsOutOfRangeType();
	if (!only || !strcmp(only, "close"))
		closeHandlesNullAndStaleFd();
	if (!only || !strcmp(only, "gets"))
		getsHandlesBoundsAndBlockBoundaryCr();
	if (!only || !strcmp(only, "ioerr"))
		fileIoErrorsAreHandledSafely();
	if (!only || !strcmp(only, "list"))
		removeVirtualFileListRemovesAdjacentDuplicates();
	return TEST_RESULT();
}
