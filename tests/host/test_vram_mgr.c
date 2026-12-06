#include "oslib.h"
#include "test.h"

#define BASE OSL_VRAM_BASE
#define addr(p) ((u32)(uintptr_t)(p))

extern int osl_vramSize;

static void allocRoundsTo16AndIsContiguous(void) {
	void *a = oslVramMgrAllocBlock(100);
	void *b = oslVramMgrAllocBlock(16);
	CHECK_EQ(addr(a), BASE);
	CHECK_EQ(addr(b), BASE + 112);
	oslVramMgrFreeBlock(b, 16);
	oslVramMgrFreeBlock(a, 100);
}

static void rejectsInvalidSizes(void) {
	CHECK(oslVramMgrAllocBlock(0) == NULL);
	CHECK(oslVramMgrAllocBlock(-1) == NULL);
	CHECK(oslVramMgrAllocBlock(INT_MAX) == NULL);
	CHECK(oslVramMgrAllocBlock(OSL_VRAM_SIZE + 16) == NULL);
}

static void freedHoleIsReused(void) {
	void *a = oslVramMgrAllocBlock(64);
	void *b = oslVramMgrAllocBlock(64);
	void *c = oslVramMgrAllocBlock(64);
	CHECK(oslVramMgrFreeBlock(b, 64));
	CHECK_EQ(addr(oslVramMgrAllocBlock(64)), addr(b));
	oslVramMgrFreeBlock(a, 64);
	oslVramMgrFreeBlock(b, 64);
	oslVramMgrFreeBlock(c, 64);
}

static void freeingEverythingCoalesces(void) {
	void *blocks[8];
	for (int i = 0; i < 8; i++)
		blocks[i] = oslVramMgrAllocBlock(1024);
	// Free out of order so merging has to happen on both sides
	for (int i = 0; i < 8; i += 2)
		oslVramMgrFreeBlock(blocks[i], 1024);
	for (int i = 1; i < 8; i += 2)
		oslVramMgrFreeBlock(blocks[i], 1024);
	CHECK_EQ(addr(oslVramMgrAllocBlock(OSL_VRAM_SIZE)), BASE);
	oslVramMgrFreeBlock((void *)(uintptr_t)BASE, OSL_VRAM_SIZE);
}

static void unknownBlockIsRejected(void) {
	CHECK_EQ(oslVramMgrFreeBlock((void *)(uintptr_t)(BASE + 48), 16), 0);
}

static void growsBlockTablePastDefaultSize(void) {
	// 1024 entries is the initial table; 2000 live blocks forces a realloc
	enum { N = 2000 };
	for (int i = 0; i < N; i++)
		CHECK_EQ(addr(oslVramMgrAllocBlock(16)), BASE + i * 16);
	for (int i = 0; i < N; i++)
		CHECK(oslVramMgrFreeBlock((void *)(uintptr_t)(BASE + i * 16), 16));
	CHECK_EQ(addr(oslVramMgrAllocBlock(OSL_VRAM_SIZE)), BASE);
}

// Shrinking below what is allocated must fail and leave the region as it was
static void shrinkBelowAllocatedIsRejected(void) {
	void *a = oslVramMgrAllocBlock(1536 << 10);
	CHECK_EQ(addr(a), BASE);
	CHECK_EQ(oslVramMgrSetParameters((void *)(uintptr_t)BASE, 1 << 20), 0);
	CHECK_EQ(osl_vramSize, OSL_VRAM_SIZE);
	CHECK(oslVramMgrAllocBlock(2 << 20) == NULL);
	void *b = oslVramMgrAllocBlock(512 << 10); // the rest of the unchanged region
	CHECK_EQ(addr(b), BASE + (1536 << 10));
	oslVramMgrFreeBlock(b, 512 << 10);
	oslVramMgrFreeBlock(a, 1536 << 10);
}

// Calling oslVramMgrSetParameters before oslVramMgrInit must fail safely instead of reading osl_vramBlocks[-1]
static void setParametersBeforeInitIsRejected(void) {
	CHECK_EQ(oslVramMgrSetParameters((void *)(uintptr_t)BASE, 1 << 20), 0);
}

// Unmanaged mode without oslVramMgrSetParameters must start at osl_vramBase, allow exact full-size
// allocations (no >= off-by-one), reject u32 wraparound, and clamp underflow on free
static void unmanagedModeWithoutSetParameters(void) {
	osl_useVramManager = 0;
	oslVramMgrInit();

	void *a = oslVramMgrAllocBlock(16);
	CHECK_EQ(addr(a), BASE);
	CHECK(oslVramMgrFreeBlock(a, 16));

	// Exact full VRAM size must fit
	void *full = oslVramMgrAllocBlock(OSL_VRAM_SIZE);
	CHECK_EQ(addr(full), BASE);
	CHECK(oslVramMgrAllocBlock(16) == NULL);

	// Huge free must clamp to BASE rather than wrapping around u32
	CHECK(oslVramMgrFreeBlock(full, 0x70000000));
	CHECK_EQ(osl_currentVramPtr, BASE);

	// Huge size that would wrap osl_currentVramPtr + blockSize must be rejected
	oslVramMgrSetParameters((void *)(uintptr_t)0xC0000000u, OSL_VRAM_SIZE);
	CHECK(oslVramMgrAllocBlock(0x40000000) == NULL);

	// Region crossing UINT32_MAX must be rejected by both SetParameters and AllocBlock
	CHECK_EQ(oslVramMgrSetParameters((void *)(uintptr_t)0xFFFFFFF0u, 32), 0);
	extern u32 osl_vramBase;
	osl_vramBase = 0xFFFFFFF0u;
	osl_vramSize = 32;
	osl_currentVramPtr = 0xFFFFFFF0u;
	CHECK(oslVramMgrAllocBlock(32) == NULL);
	CHECK_EQ(osl_currentVramPtr, 0xFFFFFFF0u);

	// Restore defaults for managed-mode tests
	oslVramMgrSetParameters((void *)(uintptr_t)BASE, OSL_VRAM_SIZE);
	osl_useVramManager = 1;
}

int main(int argc, char **argv) {
	const char *only = (argc > 1) ? argv[1] : NULL;
	if (!only || !strcmp(only, "preinit"))
		setParametersBeforeInitIsRejected();
	if (!only || !strcmp(only, "unmanaged"))
		unmanagedModeWithoutSetParameters();
	if (!only || !strcmp(only, "managed")) {
		oslVramMgrInit();
		allocRoundsTo16AndIsContiguous();
		rejectsInvalidSizes();
		freedHoleIsReused();
		freeingEverythingCoalesces();
		unknownBlockIsRejected();
		shrinkBelowAllocatedIsRejected();
		growsBlockTablePastDefaultSize();
	}
	return TEST_RESULT();
}
