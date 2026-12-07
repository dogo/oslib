#include "oslib.h"
#include "vfpu.h"
#include "vfpu_ops.h"
#include "test.h"

#include <math.h>
#include <stdint.h>

extern float oslSin(float angle, float dist);
extern float oslCos(float angle, float dist);

static int nearf(float got, float want, float tol) {
	return fabsf(got - want) <= tol;
}

// Expected 32-bit Allegrex instruction words verified with psp-as + psp-objdump.
static void test_load_store_encodings(void) {
	CHECK_EQ((uint32_t)lv_q(Q_C000, 0, R_a0, 0), 0xd8800000u);
	CHECK_EQ((uint32_t)lv_q(Q_C400, 4, R_a0, 0), 0xd8900010u);
	CHECK_EQ((uint32_t)lv_q(Q_C730, -4, R_a0, 0), 0xd89ffff0u);
	CHECK_EQ((uint32_t)lv_q(Q_R000, 0, R_a0, 0), 0xd8800001u);
	CHECK_EQ((uint32_t)lv_q(Q_R703, 0, R_a0, 0), 0xd89f0001u);

	CHECK_EQ((uint32_t)sv_q(Q_C000, 0, R_a0, 0), 0xf8800000u);
	CHECK_EQ((uint32_t)sv_q(Q_C400, 0, R_a0, 1), 0xf8900002u);
	CHECK_EQ((uint32_t)sv_q(Q_R000, 0, R_a0, 0), 0xf8800001u);
	CHECK_EQ((uint32_t)sv_q(Q_R703, 0, R_a0, 0), 0xf89f0001u);
	CHECK_EQ((uint32_t)sv_q(Q_R703, 0, R_a0, 1), 0xf89f0003u);

	CHECK_EQ((uint32_t)lv_s(S_S000, 0, R_a0, 0), 0xc8800000u);
	CHECK_EQ((uint32_t)lv_s(S_S010, 1, R_a0, 0), 0xc8810004u);
	CHECK_EQ((uint32_t)lv_s(S_S400, 0, R_a0, 0), 0xc8900000u);
	CHECK_EQ((uint32_t)lv_s(S_S001, 0, R_a0, 0), 0xc8800001u);
	CHECK_EQ((uint32_t)lv_s(S_S002, 0, R_a0, 0), 0xc8800002u);
	CHECK_EQ((uint32_t)lv_s(S_S703, 0, R_a0, 0), 0xc89c0003u);
	CHECK_EQ((uint32_t)lv_s(S_S733, -1, R_a0, 0), 0xc89fffffu);
}

static void test_short_to_int_encodings(void) {
	CHECK_EQ((uint32_t)vus2i_s(Q_C000, S_S010), 0xd03a0100u);
	CHECK_EQ((uint32_t)vus2i_p(Q_C100, Q_C010), 0xd03a0184u);
	CHECK_EQ((uint32_t)vs2i_s(Q_C000, S_S010), 0xd03b0100u);
	CHECK_EQ((uint32_t)vs2i_p(Q_C100, Q_C010), 0xd03b0184u);
}

static void test_unary_macro_parenthesization(void) {
	CHECK_EQ((uint32_t)vsin_s(S_S703, S_S000 + 1), (uint32_t)vsin_s(S_S703, S_S010));
	CHECK_EQ((uint32_t)vcos_s(S_S703, S_S000 + 1), (uint32_t)vcos_s(S_S703, S_S010));
	CHECK_EQ((uint32_t)vrcp_s(S_S703, S_S000 + 1), (uint32_t)vrcp_s(S_S703, S_S010));
	CHECK_EQ((uint32_t)vsqrt_s(S_S703, S_S000 + 1), (uint32_t)vsqrt_s(S_S703, S_S010));
}

static void test_non_psp_trig_fallback(void) {
	CHECK(nearf(oslVfpu_sinf(0.0f, 100.0f), 0.0f, 1e-4f));
	CHECK(nearf(oslVfpu_sinf(3.14159265f / 2.0f, 100.0f), 100.0f, 1e-3f));
	CHECK(nearf(oslVfpu_cosf(0.0f, 100.0f), 100.0f, 1e-4f));
	CHECK(nearf(oslVfpu_cosf(3.14159265f, 100.0f), -100.0f, 1e-3f));
	CHECK(nearf(oslSin(30.0f, 100.0f), 50.0f, 1e-3f));
	CHECK(nearf(oslCos(60.0f, 100.0f), 50.0f, 1e-3f));
}

int main(void) {
	test_load_store_encodings();
	test_short_to_int_encodings();
	test_unary_macro_parenthesization();
	test_non_psp_trig_fallback();
	return TEST_RESULT();
}
