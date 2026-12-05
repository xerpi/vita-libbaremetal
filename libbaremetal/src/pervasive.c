#include <stddef.h>
#include "pervasive.h"
#include "utils.h"

#define PERVASIVE_RESET_BASE_ADDR   0xE3101000
#define PERVASIVE_GATE_BASE_ADDR    0xE3102000
#define PERVASIVE_BASECLK_BASE_ADDR 0xE3103000
#define PERVASIVE_MISC_BASE_ADDR    0xE3100000
#define PERVASIVE2_BASE_ADDR	    0xE3110000

#define PERVASIVE_MISC_SOC_REVISION 0x000

#define PERVASIVE_BASECLK_MSIF ((void *)(PERVASIVE_BASECLK_BASE_ADDR + 0xB0))
#define PERVASIVE_BASECLK_DSI_REGS(i) \
	((void *)(PERVASIVE_BASECLK_BASE_ADDR + 0x180 - (i) * 0x80))
#define PERVASIVE_BASECLK_HDMI_CLOCK \
	((void *)(PERVASIVE_BASECLK_BASE_ADDR + 0x1D0))

struct pervasive_dsi_timing_subinfo {
	uint32_t unk00;
	uint32_t unk04;
	uint32_t unk08;
};

struct pervasive_dsi_timing_info {
	uint32_t baseclk_0x24_value;
	uint32_t unk04;
	const struct pervasive_dsi_timing_subinfo *subinfo;
	uint32_t unk0C;
	uint32_t unk10;
	uint32_t unk14;
	uint32_t unk18;
	uint32_t unk1C;
	uint32_t unk20;
	uint32_t unk24;
};

static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_0 = {
	0x17, 0xB01, 0x4180301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_1 = {
	0x4C074C, 0x904, 0x10180301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_2 = {
	0x31, 0xC00, 0x4180301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_3 = {
	0x2014F, 0xA00, 0x10000301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_4 = {
	0x20027, 0x203, 0x10000301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_5 = {
	0x60063, 0xA01, 0x10000301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_6 = {
	0x20031, 0x202, 0x10000301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_7 = {
	0x1A, 0xC01, 0x8100301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_8 = {
	0x10052, 0x800, 0x4180301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_9 = {
	0x20147, 0xA00, 0x10000301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_10 = {
	0x20143, 0xA00, 0x10000301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_11 = {
	0x34, 0xA00, 0x8100301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_12 = {
	0x31, 0xA00, 0x4180301
};
static const struct pervasive_dsi_timing_subinfo pervasive_dsi_subinfo_13 = {
	0x60063, 0xC01, 0x10000301
};

static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1006301 = {
	0x10,	   0,	       &pervasive_dsi_subinfo_0,
	0xC0060,   1,	       0x10000301,
	0,	   0x40592EC5, 0,
	0x40392EC5
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1080000 = {
	0,	   0,	       &pervasive_dsi_subinfo_1,
	0xF,	   2,	       0x4180301,
	0,	   0x405B0000, 0,
	0x403B0000
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1258741 = {
	0x10,	    1,		&pervasive_dsi_subinfo_2,
	0xA014F,    0x200,	0x10000301,
	0xA0000000, 0x405F77F1, 0x40000000,
	0x40392CC1
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1350000 = {
	0,	   1,	       &pervasive_dsi_subinfo_1,
	0x27,	   0x100,      0x4180301,
	0,	   0x4070E000, 0,
	0x404B0000
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1558442 = {
	0x10,	    0,		&pervasive_dsi_subinfo_3,
	0x140713,   0x100,	0x10000301,
	0x40000000, 0x40637B03, 0x40000000,
	0x40437B03
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1600000 = {
	0x10,	   0,	       &pervasive_dsi_subinfo_4,
	0x2001F,   0x100,      0x4180301,
	0,	   0x40640000, 0,
	0x40440000
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_1948052 = {
	0x10,	    1,		&pervasive_dsi_subinfo_5,
	0x80163,    0,		0x10000301,
	0x40000000, 0x406859C4, 0x60000000,
	0x40437B03
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2000000 = {
	0x10,	   1,	       &pervasive_dsi_subinfo_6,
	0x5001F,   0,	       0x4180301,
	0,	   0x40690000, 0,
	0x40440000
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2243100 = {
	0x10,	    2,		&pervasive_dsi_subinfo_7,
	0x1001F,    0,		0x4180301,
	0xA0000000, 0x406C09D8, 0x20000000,
	0x4042B13B
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2298462 = {
	0x10,	    2,		&pervasive_dsi_subinfo_8,
	0xC005F,    0,		0x4180301,
	0xC0000000, 0x406CBB13, 0x80000000,
	0x40432762
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2356363 = {
	0x10,	   2,	       &pervasive_dsi_subinfo_9,
	0x9004F,   0,	       0x8100301,
	0,	   0x406B0000, 0,
	0x40420000
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2600000 = {
	0x10,	   0,	       &pervasive_dsi_subinfo_4,
	0x20019,   0,	       0x4180301,
	0,	   0x40704000, 0,
	0x40504000
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2653427 = {
	0x10,	    0,		&pervasive_dsi_subinfo_10,
	0xC007B,    0,		0x10000301,
	0x80000000, 0x4070957B, 0x80000000,
	0x4050957B
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2727273 = {
	0x10,	    0,		&pervasive_dsi_subinfo_4,
	0xA0063,    0,		0x10000301,
	0xE0000000, 0x40710BA2, 0xE0000000,
	0x40510BA2
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2967033 = {
	0x10,	    0,		&pervasive_dsi_subinfo_2,
	0x6004F,    0,		0x8100301,
	0xC0000000, 0x40728B40, 0xC0000000,
	0x40528B40
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_2970000 = {
	0,	   0,	       &pervasive_dsi_subinfo_1,
	0x2B,	   0,	       0x4180301,
	0,	   0x40729000, 0,
	0x40529000
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_3252273 = {
	0x10,	   1,	       &pervasive_dsi_subinfo_11,
	0x30027,   0,	       0x4180301,
	0,	   0x407453A3, 0xC0000000,
	0x405042E8
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_3409091 = {
	0x10,	    1,		&pervasive_dsi_subinfo_12,
	0x80063,    0,		0x10000301,
	0xA0000000, 0x40754E8B, 0xE0000000,
	0x40510BA2
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_3708791 = {
	0x10,	    1,		&pervasive_dsi_subinfo_13,
	0x31,	    0,		0x4180301,
	0xE0000000, 0x40772E10, 0xC0000000,
	0x40528B40
};
static const struct pervasive_dsi_timing_info pervasive_dsi_timing_3712500 = {
	0,	   1,	       &pervasive_dsi_subinfo_1,
	0x36,	   0,	       0x8100301,
	0,	   0x40773400, 0,
	0x40529000
};

static const struct {
	uint32_t pixelclock;
	const struct pervasive_dsi_timing_info *timing_info;
} pervasive_dsi_timing_info_lookup[] = {
	{ 1'006'301, &pervasive_dsi_timing_1006301 },
	{ 1'080'000, &pervasive_dsi_timing_1080000 },
	{ 1'258'741, &pervasive_dsi_timing_1258741 },
	{ 1'350'000, &pervasive_dsi_timing_1350000 },
	{ 1'558'442, &pervasive_dsi_timing_1558442 },
	{ 1'600'000, &pervasive_dsi_timing_1600000 },
	{ 1'948'052, &pervasive_dsi_timing_1948052 },
	{ 2'000'000, &pervasive_dsi_timing_2000000 },
	{ 2'243'100, &pervasive_dsi_timing_2243100 },
	{ 2'298'462, &pervasive_dsi_timing_2298462 },
	{ 2'356'363, &pervasive_dsi_timing_2356363 },
	{ 2'600'000, &pervasive_dsi_timing_2600000 },
	{ 2'653'427, &pervasive_dsi_timing_2653427 },
	{ 2'727'273, &pervasive_dsi_timing_2727273 },
	{ 2'967'033, &pervasive_dsi_timing_2967033 },
	{ 2'970'000, &pervasive_dsi_timing_2970000 },
	{ 3'252'273, &pervasive_dsi_timing_3252273 },
	{ 3'409'091, &pervasive_dsi_timing_3409091 },
	{ 3'708'791, &pervasive_dsi_timing_3708791 },
	{ 3'712'500, &pervasive_dsi_timing_3712500 },
};

static inline void pervasive_mask_or(uint32_t addr, uint32_t val)
{
	volatile unsigned long tmp;

	__asm__ volatile("ldr %0, [%1]\n\t"
			 "orr %0, %2\n\t"
			 "str %0, [%1]\n\t"
			 "dmb\n\t"
			 "ldr %0, [%1]\n\t"
			 "dsb\n\t"
			 : "=&r"(tmp)
			 : "r"(addr), "r"(val));
}

static inline void pervasive_mask_and_not(uint32_t addr, uint32_t val)
{
	volatile unsigned long tmp;

	__asm__ volatile("ldr %0, [%1]\n\t"
			 "bic %0, %2\n\t"
			 "str %0, [%1]\n\t"
			 "dmb\n\t"
			 "ldr %0, [%1]\n\t"
			 "dsb\n\t"
			 : "=&r"(tmp)
			 : "r"(addr), "r"(val));
}

static const struct pervasive_dsi_timing_info *
pervasive_get_dsi_timing_info_for_pixelclock(uint32_t pixelclock)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(pervasive_dsi_timing_info_lookup); i++) {
		if (pervasive_dsi_timing_info_lookup[i].pixelclock ==
		    pixelclock)
			return pervasive_dsi_timing_info_lookup[i].timing_info;
	}

	return nullptr;
}

uint32_t pervasive_get_soc_revision(void)
{
	return read32(PERVASIVE_MISC_BASE_ADDR + PERVASIVE_MISC_SOC_REVISION);
}

void pervasive_clock_enable_uart(int bus)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 0x120 + 4 * bus, 1);
}

void pervasive_reset_exit_uart(int bus)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + 0x120 + 4 * bus, 1);
}

void pervasive_clock_enable_gpio(void)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 0x100, 1);
}

void pervasive_reset_exit_gpio(void)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + 0x100, 1);
}

void pervasive_clock_enable_i2c(int bus)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 0x110 + 4 * bus, 1);
}

void pervasive_reset_exit_i2c(int bus)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + 0x110 + 4 * bus, 1);
}

void pervasive_clock_enable_spi(int bus)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 0x104 + 4 * bus, 1);
}

void pervasive_clock_disable_spi(int bus)
{
	pervasive_mask_and_not(PERVASIVE_GATE_BASE_ADDR + 0x104 + 4 * bus, 1);
}

void pervasive_reset_exit_spi(int bus)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + 0x104 + 4 * bus, 1);
}

void pervasive_clock_enable_dsi(int bus, int value)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 0x80 + 4 * bus, value);
}

void pervasive_reset_exit_dsi(int bus, int value)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + 0x80 + 4 * bus,
			       value);
}

void pervasive_clock_enable_msif(void)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 0xB0, 1);
}

void pervasive_clock_disable_msif(void)
{
	pervasive_mask_and_not(PERVASIVE_GATE_BASE_ADDR + 0xB0, 1);
}

void pervasive_reset_exit_msif(void)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + 0xB0, 1);
}

void pervasive_reset_enter_msif(void)
{
	pervasive_mask_or(PERVASIVE_RESET_BASE_ADDR + 0xB0, 1);
}

void pervasive_clock_enable_sdif(int bus)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 0xA0 + 4 * bus, 1);
}

void pervasive_clock_disable_sdif(int bus)
{
	pervasive_mask_and_not(PERVASIVE_GATE_BASE_ADDR + 0xA0 + 4 * bus, 1);
}

void pervasive_reset_exit_sdif(int bus)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + 0xA0 + 4 * bus, 1);
}

void pervasive_reset_enter_sdif(int bus)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 0xA0 + 4 * bus, 1);
}

void pervasive_dsi_set_pixelclock(int bus, int pixelclock)
{
	volatile uint32_t *baseclk_dsi_regs = PERVASIVE_BASECLK_DSI_REGS(bus);
	const struct pervasive_dsi_timing_info *timing_info =
		pervasive_get_dsi_timing_info_for_pixelclock(pixelclock);

	baseclk_dsi_regs[2] = 1;
	baseclk_dsi_regs[1] = 1;
	baseclk_dsi_regs[1];
	dsb();

	baseclk_dsi_regs[9] = timing_info->baseclk_0x24_value;
	baseclk_dsi_regs[0] = 1;
	baseclk_dsi_regs[0];
	dsb();

	if (timing_info->baseclk_0x24_value & 0x10) {
		const struct pervasive_dsi_timing_subinfo *timing_subinfo =
			timing_info->subinfo;

		baseclk_dsi_regs[0xC] = timing_subinfo->unk00;
		baseclk_dsi_regs[0xD] = timing_subinfo->unk04;
		baseclk_dsi_regs[0xE] = timing_subinfo->unk08;
		baseclk_dsi_regs[0] = 0;
		baseclk_dsi_regs[0];
		dsb();

		delay(1000);
	}

	baseclk_dsi_regs[0x10] = timing_info->unk0C;
	baseclk_dsi_regs[0x11] = timing_info->unk10;
	baseclk_dsi_regs[0x12] = timing_info->unk14;
	baseclk_dsi_regs[8] = timing_info->unk04;
	baseclk_dsi_regs[1] = 0;
	baseclk_dsi_regs[1];
	dsb();

	delay(1000);

	baseclk_dsi_regs[2] = 0;
	baseclk_dsi_regs[2];
	dsb();
}

void pervasive_dsi_misc_unk_enable(int bus)
{
	volatile uint32_t *pervasive_misc_regs =
		(void *)PERVASIVE_MISC_BASE_ADDR;

	if (bus)
		pervasive_misc_regs[0x52] = 0;
	else
		pervasive_misc_regs[0x50] = 0;

	dmb();
}

void pervasive_dsi_misc_unk_disable(int bus)
{
	volatile uint32_t *pervasive_misc_regs =
		(void *)PERVASIVE_MISC_BASE_ADDR;

	if (bus)
		pervasive_misc_regs[0x52] = 1;
	else
		pervasive_misc_regs[0x50] = 1;

	dmb();
}

void pervasive_hdmi_clock_set_enabled(int enable)
{
	*(volatile uint32_t *)PERVASIVE_BASECLK_HDMI_CLOCK = enable;
	dmb();
}

int pervasive_msif_get_card_insert_state(void)
{
	return *(volatile uint32_t *)(PERVASIVE2_BASE_ADDR + 0xF40) & 1;
}

uint32_t pervasive_msif_unk(void)
{
	uint32_t val;
	volatile uint32_t *pervasive2_regs = (void *)PERVASIVE2_BASE_ADDR;

	val = pervasive2_regs[0x3D1];
	pervasive2_regs[0x3D1] = val;
	pervasive2_regs[0x3D1];
	dsb();

	return val;
}

void pervasive_msif_set_clock(uint32_t clock)
{
	uint32_t val;
	volatile uint32_t *baseclk_msif_regs = PERVASIVE_BASECLK_MSIF;

	if ((clock & ~(1 << 2)) > 2)
		return;

	if (clock & (1 << 2))
		val = 0x10000;
	else
		val = 0;

	*baseclk_msif_regs = (clock & 0b11) | val;
	dmb();
}

void pervasive_sdif_misc_0x110_0x11C(int bus, uint32_t value)
{
	if ((bus < 4) && ((value & 0xfffff8ff) == 0)) {
		write32(value, PERVASIVE_MISC_BASE_ADDR + 0x110 + bus * 4);
		dmb();
	}
}

void pervasive_sdif_misc_0x124(int bus, uint32_t value)
{
	if ((bus < 4) && (value < 2)) {
		uint32_t tmp = read32(PERVASIVE_MISC_BASE_ADDR + 0x124);
		tmp &= ~(1 << (bus & 0xff));
		tmp |= value << (bus & 0xff);
		write32(tmp, PERVASIVE_MISC_BASE_ADDR + 0x124);
		dmb();
	}
}

void pervasive_sdif_misc_0x310(int bus, uint32_t value)
{
	if ((bus < 4) && (value < 7)) {
		uint32_t tmp = read32(PERVASIVE_MISC_BASE_ADDR + 0x310);
		tmp &= ~(7 << ((bus << 3) & 0xff));
		tmp |= value << ((bus << 3) & 0xff);
		write32(tmp, PERVASIVE_MISC_BASE_ADDR + 0x310);
		dmb();
	}
}
