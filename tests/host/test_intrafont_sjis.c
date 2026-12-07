#include "intraFont.h"
#include "test.h"

int main(void) {
	unsigned char *cursor = NULL;
	CHECK_EQ(intraFontSJIS2UCS2(NULL), 0);
	CHECK_EQ(intraFontSJIS2UCS2(&cursor), 0);
	CHECK(cursor == NULL);

	struct {
		unsigned char bytes[3];
		unsigned short expected;
		int consumed;
	} cases[] = {
		{ { 'A' }, 0x0041, 1 },
		{ { '0' }, 0x0030, 1 },
		{ { ' ' }, 0x0020, 1 },
		{ { 0x7f }, 0x007f, 1 },
		{ { 0x00 }, 0x0000, 1 },
		{ { 0xa0 }, 0xff60, 1 },
		{ { 0xa1 }, 0xff61, 1 },
		{ { 0xb1 }, 0xff71, 1 },
		{ { 0xdf }, 0xff9f, 1 },
		{ { 0x81, 0x40 }, 0x3000, 2 },
		{ { 0x81, 0x7e }, 0x00d7, 2 },
		{ { 0x81, 0x80 }, 0x00f7, 2 },
		{ { 0x82, 0xa0 }, 0x3042, 2 },
		{ { 0x83, 0x40 }, 0x30a1, 2 },
		{ { 0x88, 0x9f }, 0x4e9c, 2 },
		{ { 0x93, 0xfa }, 0x65e5, 2 },
		{ { 0xe0, 0x40 }, 0x6f3e, 2 },
		{ { 0xfa, 0x40 }, 0x2170, 2 },
		{ { 0xfc, 0x40 }, 0x9adc, 2 },
		{ { 0x82 }, 0x30fb, 1 },
		{ { 0xe0 }, 0x30fb, 1 },
		{ { 0x80, 0x40 }, 0x30fb, 1 },
		{ { 0xfd, 0x40 }, 0x30fb, 1 },
		{ { 0xfe, 0x40 }, 0x30fb, 1 },
		{ { 0xff, 0x40 }, 0x30fb, 1 },
		{ { 0x81, 0x3f }, 0x30fb, 1 },
		{ { 0x81, 0x7f }, 0x30fb, 1 },
		{ { 0x81, 0xfd }, 0x30fb, 1 },
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		cursor = cases[i].bytes;
		CHECK_EQ(intraFontSJIS2UCS2(&cursor), cases[i].expected);
		CHECK(cursor == cases[i].bytes + cases[i].consumed);
	}

	unsigned char mixed[] = { 'A', 0xb1, 0x82, 0xa0, 0 };
	cursor = mixed;
	CHECK_EQ(intraFontSJIS2UCS2(&cursor), 0x0041);
	CHECK_EQ(intraFontSJIS2UCS2(&cursor), 0xff71);
	CHECK_EQ(intraFontSJIS2UCS2(&cursor), 0x3042);
	CHECK(cursor == mixed + 4);
	return TEST_RESULT();
}
