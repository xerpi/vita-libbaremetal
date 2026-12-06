#include "pervasive_data.h"

/* PLL coefficients, shared by the clocks below */
/* clang-format off */
static const uint32_t pervasive_pll_0[3] = {0x17, 0xB01, 0x4180301};
static const uint32_t pervasive_pll_1[3] = {0x4C074C, 0x904, 0x10180301};
static const uint32_t pervasive_pll_2[3] = {0x31, 0xC00, 0x4180301};
static const uint32_t pervasive_pll_3[3] = {0x2014F, 0xA00, 0x10000301};
static const uint32_t pervasive_pll_4[3] = {0x20027, 0x203, 0x10000301};
static const uint32_t pervasive_pll_5[3] = {0x60063, 0xA01, 0x10000301};
static const uint32_t pervasive_pll_6[3] = {0x20031, 0x202, 0x10000301};
static const uint32_t pervasive_pll_7[3] = {0x1A, 0xC01, 0x8100301};
static const uint32_t pervasive_pll_8[3] = {0x10052, 0x800, 0x4180301};
static const uint32_t pervasive_pll_9[3] = {0x20147, 0xA00, 0x10000301};
static const uint32_t pervasive_pll_10[3] = {0x20143, 0xA00, 0x10000301};
static const uint32_t pervasive_pll_11[3] = {0x34, 0xA00, 0x8100301};
static const uint32_t pervasive_pll_12[3] = {0x31, 0xA00, 0x4180301};
static const uint32_t pervasive_pll_13[3] = {0x60063, 0xC01, 0x10000301};

/* Pixel clocks: PLL setup, source, dividers, and the frequency and pixel frequency in MHz */
static const struct pervasive_pixel_clock pervasive_pixel_clock_1006301 = {0x10, 0, pervasive_pll_0, {0xC0060, 1, 0x10000301}, 100.73077392578125, 25.182693481445312};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1080000 = {0, 0, pervasive_pll_1, {0xF, 2, 0x4180301}, 108.0, 27.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1258741 = {0x10, 1, pervasive_pll_2, {0xA014F, 0x200, 0x10000301}, 125.8741226196289, 25.174823760986328};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1350000 = {0, 1, pervasive_pll_1, {0x27, 0x100, 0x4180301}, 270.0, 54.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1558442 = {0x10, 0, pervasive_pll_3, {0x140713, 0x100, 0x10000301}, 155.84414672851562, 38.961036682128906};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1600000 = {0x10, 0, pervasive_pll_4, {0x2001F, 0x100, 0x4180301}, 160.0, 40.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1948052 = {0x10, 1, pervasive_pll_5, {0x80163, 0, 0x10000301}, 194.80520629882812, 38.96104049682617};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2000000 = {0x10, 1, pervasive_pll_6, {0x5001F, 0, 0x4180301}, 200.0, 40.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2243100 = {0x10, 2, pervasive_pll_7, {0x1001F, 0, 0x4180301}, 224.3076934814453, 37.38461685180664};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2298462 = {0x10, 2, pervasive_pll_8, {0xC005F, 0, 0x4180301}, 229.84616088867188, 38.30769348144531};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2356363 = {0x10, 2, pervasive_pll_9, {0x9004F, 0, 0x8100301}, 216.0, 36.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2600000 = {0x10, 0, pervasive_pll_4, {0x20019, 0, 0x4180301}, 260.0, 65.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2653427 = {0x10, 0, pervasive_pll_10, {0xC007B, 0, 0x10000301}, 265.3426513671875, 66.33566284179688};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2727273 = {0x10, 0, pervasive_pll_4, {0xA0063, 0, 0x10000301}, 272.7272644042969, 68.18181610107422};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2967033 = {0x10, 0, pervasive_pll_2, {0x6004F, 0, 0x8100301}, 296.70330810546875, 74.17582702636719};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2970000 = {0, 0, pervasive_pll_1, {0x2B, 0, 0x4180301}, 297.0, 74.25};
static const struct pervasive_pixel_clock pervasive_pixel_clock_3252273 = {0x10, 1, pervasive_pll_11, {0x30027, 0, 0x4180301}, 325.227294921875, 65.04545593261719};
static const struct pervasive_pixel_clock pervasive_pixel_clock_3409091 = {0x10, 1, pervasive_pll_12, {0x80063, 0, 0x10000301}, 340.9090881347656, 68.18181610107422};
static const struct pervasive_pixel_clock pervasive_pixel_clock_3708791 = {0x10, 1, pervasive_pll_13, {0x31, 0, 0x4180301}, 370.8791198730469, 74.17582702636719};
static const struct pervasive_pixel_clock pervasive_pixel_clock_3712500 = {0, 1, pervasive_pll_1, {0x36, 0, 0x8100301}, 371.25, 74.25};

const struct pervasive_pixel_clock_entry pervasive_pixel_clocks[] = {
	{1'006'301, &pervasive_pixel_clock_1006301},
	{1'080'000, &pervasive_pixel_clock_1080000},
	{1'258'741, &pervasive_pixel_clock_1258741},
	{1'350'000, &pervasive_pixel_clock_1350000},
	{1'558'442, &pervasive_pixel_clock_1558442},
	{1'600'000, &pervasive_pixel_clock_1600000},
	{1'948'052, &pervasive_pixel_clock_1948052},
	{2'000'000, &pervasive_pixel_clock_2000000},
	{2'243'100, &pervasive_pixel_clock_2243100},
	{2'298'462, &pervasive_pixel_clock_2298462},
	{2'356'363, &pervasive_pixel_clock_2356363},
	{2'600'000, &pervasive_pixel_clock_2600000},
	{2'653'427, &pervasive_pixel_clock_2653427},
	{2'727'273, &pervasive_pixel_clock_2727273},
	{2'967'033, &pervasive_pixel_clock_2967033},
	{2'970'000, &pervasive_pixel_clock_2970000},
	{3'252'273, &pervasive_pixel_clock_3252273},
	{3'409'091, &pervasive_pixel_clock_3409091},
	{3'708'791, &pervasive_pixel_clock_3708791},
	{3'712'500, &pervasive_pixel_clock_3712500},
};
/* clang-format on */
