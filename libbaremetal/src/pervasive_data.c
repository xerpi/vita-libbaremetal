#include "pervasive_data.h"

/* clang-format off */
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_0  = {0x17,     0xB01, 0x4180301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_1  = {0x4C074C, 0x904, 0x10180301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_2  = {0x31,     0xC00, 0x4180301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_3  = {0x2014F,  0xA00, 0x10000301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_4  = {0x20027,  0x203, 0x10000301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_5  = {0x60063,  0xA01, 0x10000301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_6  = {0x20031,  0x202, 0x10000301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_7  = {0x1A,     0xC01, 0x8100301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_8  = {0x10052,  0x800, 0x4180301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_9  = {0x20147,  0xA00, 0x10000301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_10 = {0x20143,  0xA00, 0x10000301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_11 = {0x34,     0xA00, 0x8100301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_12 = {0x31,     0xA00, 0x4180301};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_13 = {0x60063,  0xC01, 0x10000301};

static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1006301 = {0x10, 0, &pervasive_dsi_subinfo_0,  0xC0060,  1,     0x10000301, 0,          0x40592EC5, 0,          0x40392EC5};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1080000 = {0,    0, &pervasive_dsi_subinfo_1,  0xF,      2,     0x4180301,  0,          0x405B0000, 0,          0x403B0000};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1258741 = {0x10, 1, &pervasive_dsi_subinfo_2,  0xA014F,  0x200, 0x10000301, 0xA0000000, 0x405F77F1, 0x40000000, 0x40392CC1};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1350000 = {0,    1, &pervasive_dsi_subinfo_1,  0x27,     0x100, 0x4180301,  0,          0x4070E000, 0,          0x404B0000};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1558442 = {0x10, 0, &pervasive_dsi_subinfo_3,  0x140713, 0x100, 0x10000301, 0x40000000, 0x40637B03, 0x40000000, 0x40437B03};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1600000 = {0x10, 0, &pervasive_dsi_subinfo_4,  0x2001F,  0x100, 0x4180301,  0,          0x40640000, 0,          0x40440000};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1948052 = {0x10, 1, &pervasive_dsi_subinfo_5,  0x80163,  0,     0x10000301, 0x40000000, 0x406859C4, 0x60000000, 0x40437B03};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2000000 = {0x10, 1, &pervasive_dsi_subinfo_6,  0x5001F,  0,     0x4180301,  0,          0x40690000, 0,          0x40440000};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2243100 = {0x10, 2, &pervasive_dsi_subinfo_7,  0x1001F,  0,     0x4180301,  0xA0000000, 0x406C09D8, 0x20000000, 0x4042B13B};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2298462 = {0x10, 2, &pervasive_dsi_subinfo_8,  0xC005F,  0,     0x4180301,  0xC0000000, 0x406CBB13, 0x80000000, 0x40432762};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2356363 = {0x10, 2, &pervasive_dsi_subinfo_9,  0x9004F,  0,     0x8100301,  0,          0x406B0000, 0,          0x40420000};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2600000 = {0x10, 0, &pervasive_dsi_subinfo_4,  0x20019,  0,     0x4180301,  0,          0x40704000, 0,          0x40504000};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2653427 = {0x10, 0, &pervasive_dsi_subinfo_10, 0xC007B,  0,     0x10000301, 0x80000000, 0x4070957B, 0x80000000, 0x4050957B};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2727273 = {0x10, 0, &pervasive_dsi_subinfo_4,  0xA0063,  0,     0x10000301, 0xE0000000, 0x40710BA2, 0xE0000000, 0x40510BA2};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2967033 = {0x10, 0, &pervasive_dsi_subinfo_2,  0x6004F,  0,     0x8100301,  0xC0000000, 0x40728B40, 0xC0000000, 0x40528B40};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2970000 = {0,    0, &pervasive_dsi_subinfo_1,  0x2B,     0,     0x4180301,  0,          0x40729000, 0,          0x40529000};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_3252273 = {0x10, 1, &pervasive_dsi_subinfo_11, 0x30027,  0,     0x4180301,  0,          0x407453A3, 0xC0000000, 0x405042E8};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_3409091 = {0x10, 1, &pervasive_dsi_subinfo_12, 0x80063,  0,     0x10000301, 0xA0000000, 0x40754E8B, 0xE0000000, 0x40510BA2};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_3708791 = {0x10, 1, &pervasive_dsi_subinfo_13, 0x31,     0,     0x4180301,  0xE0000000, 0x40772E10, 0xC0000000, 0x40528B40};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_3712500 = {0,    1, &pervasive_dsi_subinfo_1,  0x36,     0,     0x8100301,  0,          0x40773400, 0,          0x40529000};

const struct pervasive_dsi_timing_lookup pervasive_dsi_timing_info_lookup[] = {
	{1'006'301, &pervasive_dsi_timing_1006301},
	{1'080'000, &pervasive_dsi_timing_1080000},
	{1'258'741, &pervasive_dsi_timing_1258741},
	{1'350'000, &pervasive_dsi_timing_1350000},
	{1'558'442, &pervasive_dsi_timing_1558442},
	{1'600'000, &pervasive_dsi_timing_1600000},
	{1'948'052, &pervasive_dsi_timing_1948052},
	{2'000'000, &pervasive_dsi_timing_2000000},
	{2'243'100, &pervasive_dsi_timing_2243100},
	{2'298'462, &pervasive_dsi_timing_2298462},
	{2'356'363, &pervasive_dsi_timing_2356363},
	{2'600'000, &pervasive_dsi_timing_2600000},
	{2'653'427, &pervasive_dsi_timing_2653427},
	{2'727'273, &pervasive_dsi_timing_2727273},
	{2'967'033, &pervasive_dsi_timing_2967033},
	{2'970'000, &pervasive_dsi_timing_2970000},
	{3'252'273, &pervasive_dsi_timing_3252273},
	{3'409'091, &pervasive_dsi_timing_3409091},
	{3'708'791, &pervasive_dsi_timing_3708791},
	{3'712'500, &pervasive_dsi_timing_3712500},
};
/* clang-format on */
