/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include "pervasive.h"
#include "timer.h"
#include "utils.h"

#define PERVASIVE_RESET_BASE_ADDR   0xE3101000
#define PERVASIVE_GATE_BASE_ADDR    0xE3102000
#define PERVASIVE_BASECLK_BASE_ADDR 0xE3103000
#define PERVASIVE_MISC_BASE_ADDR    ((void *)0xE3100000)
#define PERVASIVE2_BASE_ADDR	    ((void *)0xE3110000)

#define PERVASIVE_DEV_DSI(bus)	(PERVASIVE_DEV_DSI0 + (bus))
#define PERVASIVE_DEV_SDIF(bus) (PERVASIVE_DEV_SDIF0 + (bus))
#define PERVASIVE_DEV_SPI(bus)	(PERVASIVE_DEV_SPI0 + (bus))
#define PERVASIVE_DEV_I2C(bus)	(PERVASIVE_DEV_I2C0 + (bus))
#define PERVASIVE_DEV_UART(bus) (PERVASIVE_DEV_UART0 + (bus))

#define PERVASIVE_MISC_REG_SOC_REVISION 0x000
#define PERVASIVE_MISC_REG_SDIF_CONFIG(bus) \
	(0x110 + 4 * (bus))		      /* Bits 8 to 10 */
#define PERVASIVE_MISC_REG_SDIF_VOLTAGE 0x124 /* 1 << bus: 1.8 V */
#define PERVASIVE_MISC_REG_DSI0_CONTROL 0x140
#define PERVASIVE_MISC_REG_DSI1_CONTROL 0x148
#define PERVASIVE_MISC_REG_SDIF_MODE	0x310 /* 3 bits per bus, at bus * 8 */

#define PERVASIVE_BASECLK_REG_MSIF	    0x0B0
#define PERVASIVE_BASECLK_REG_DSI(bus)	    (0x180 - (bus) * 0x80)
#define PERVASIVE_BASECLK_REG_CEC_CLOCK_OUT 0x1D0

/* Registers in each DSI pixel clock block */
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET	     0x00
#define PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET	     0x04
#define PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET	     0x08
#define PERVASIVE_PIXEL_CLOCK_REG_SOURCE	     0x20
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_CONFIG	     0x24
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_COEFFICIENT(n) (0x30 + 4 * (n))
#define PERVASIVE_PIXEL_CLOCK_REG_DIVIDER(n)	     (0x40 + 4 * (n))

#define PERVASIVE2_REG_MSIF_CARD_INSERT 0xF40
#define PERVASIVE2_REG_MSIF_INTERRUPT 0xF44 /* Bit 0 removed, bit 1 inserted */

#define PERVASIVE_BASECLK_MSIF \
	((void *)(PERVASIVE_BASECLK_BASE_ADDR + PERVASIVE_BASECLK_REG_MSIF))
#define PERVASIVE_BASECLK_DSI_REGS(bus) \
	((void *)(PERVASIVE_BASECLK_BASE_ADDR + PERVASIVE_BASECLK_REG_DSI(bus)))
#define PERVASIVE_BASECLK_CEC_CLOCK_OUT         \
	((void *)(PERVASIVE_BASECLK_BASE_ADDR + \
		  PERVASIVE_BASECLK_REG_CEC_CLOCK_OUT))

/* Bit 4 of the PLL configuration: the PLL is used, with these coefficients */
#define PERVASIVE_PIXEL_CLOCK_PLL_USED 0x10

/*
 * Devices in the reset and clock gate blocks, one register each, numbered
 * as in psp2ref (github.com/SKGleba/psp2ref)
 */
enum pervasive_dev {
	PERVASIVE_DEV_DSI0 = 32,
	PERVASIVE_DEV_DSI1 = 33,
	PERVASIVE_DEV_IFTU = 34,
	PERVASIVE_DEV_SDIF0 = 40,
	PERVASIVE_DEV_SDIF1 = 41,
	PERVASIVE_DEV_SDIF2 = 42,
	PERVASIVE_DEV_SDIF3 = 43,
	PERVASIVE_DEV_MSIF = 44,
	PERVASIVE_DEV_GPIO = 64,
	PERVASIVE_DEV_SPI0 = 65,
	PERVASIVE_DEV_SPI1 = 66,
	PERVASIVE_DEV_SPI2 = 67,
	PERVASIVE_DEV_I2C0 = 68,
	PERVASIVE_DEV_I2C1 = 69,
	PERVASIVE_DEV_UART0 = 72,
};

struct pervasive_pixel_clock {
	uint32_t pll_config;
	uint32_t source;
	const uint32_t *pll_coefficient; /* 3 words */
	uint32_t divider[3];
	double frequency;	/* MHz */
	double pixel_frequency; /* MHz */
};

struct pervasive_pixel_clock_entry {
	uint32_t pixelclock; /* 100 Hz units */
	const struct pervasive_pixel_clock *clock;
};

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

static const struct pervasive_pixel_clock_entry pervasive_pixel_clocks[] = {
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

static inline uint32_t pervasive_reg_read(volatile uint32_t *regs, uint32_t reg)
{
	return regs[reg / 4];
}

static inline void pervasive_reg_write(volatile uint32_t *regs, uint32_t reg,
				       uint32_t val)
{
	regs[reg / 4] = val;
}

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

static inline void pervasive_gate_set(uint32_t dev, uint32_t mask)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + 4 * dev, mask);
}

static inline void pervasive_gate_clear(uint32_t dev, uint32_t mask)
{
	pervasive_mask_and_not(PERVASIVE_GATE_BASE_ADDR + 4 * dev, mask);
}

static inline void pervasive_reset_set(uint32_t dev, uint32_t mask)
{
	pervasive_mask_or(PERVASIVE_RESET_BASE_ADDR + 4 * dev, mask);
}

static inline void pervasive_reset_clear(uint32_t dev, uint32_t mask)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + 4 * dev, mask);
}

static const struct pervasive_pixel_clock *pervasive_find_pixel_clock(
	uint32_t pixelclock)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(pervasive_pixel_clocks); i++) {
		if (pervasive_pixel_clocks[i].pixelclock == pixelclock)
			return pervasive_pixel_clocks[i].clock;
	}

	return nullptr;
}

uint32_t pervasive_get_soc_revision(void)
{
	return read32(PERVASIVE_MISC_BASE_ADDR +
		      PERVASIVE_MISC_REG_SOC_REVISION);
}

void pervasive_clock_enable_uart(int bus)
{
	pervasive_gate_set(PERVASIVE_DEV_UART(bus), 1);
}

void pervasive_reset_exit_uart(int bus)
{
	pervasive_reset_clear(PERVASIVE_DEV_UART(bus), 1);
}

void pervasive_clock_enable_gpio(void)
{
	pervasive_gate_set(PERVASIVE_DEV_GPIO, 1);
}

void pervasive_reset_exit_gpio(void)
{
	pervasive_reset_clear(PERVASIVE_DEV_GPIO, 1);
}

void pervasive_clock_enable_i2c(int bus)
{
	pervasive_gate_set(PERVASIVE_DEV_I2C(bus), 1);
}

void pervasive_reset_exit_i2c(int bus)
{
	pervasive_reset_clear(PERVASIVE_DEV_I2C(bus), 1);
}

void pervasive_clock_enable_spi(int bus)
{
	pervasive_gate_set(PERVASIVE_DEV_SPI(bus), 1);
}

void pervasive_clock_disable_spi(int bus)
{
	pervasive_gate_clear(PERVASIVE_DEV_SPI(bus), 1);
}

void pervasive_reset_exit_spi(int bus)
{
	pervasive_reset_clear(PERVASIVE_DEV_SPI(bus), 1);
}

void pervasive_clock_enable_dsi(int bus, uint32_t mask)
{
	pervasive_gate_set(PERVASIVE_DEV_DSI(bus), mask);
}

void pervasive_reset_exit_dsi(int bus, uint32_t mask)
{
	pervasive_reset_clear(PERVASIVE_DEV_DSI(bus), mask);
}

void pervasive_clock_enable_msif(void)
{
	pervasive_gate_set(PERVASIVE_DEV_MSIF, 1);
}

void pervasive_clock_disable_msif(void)
{
	pervasive_gate_clear(PERVASIVE_DEV_MSIF, 1);
}

void pervasive_reset_exit_msif(void)
{
	pervasive_reset_clear(PERVASIVE_DEV_MSIF, 1);
}

void pervasive_reset_enter_msif(void)
{
	pervasive_reset_set(PERVASIVE_DEV_MSIF, 1);
}

void pervasive_clock_enable_sdif(int bus)
{
	pervasive_gate_set(PERVASIVE_DEV_SDIF(bus), 1);
}

void pervasive_clock_disable_sdif(int bus)
{
	pervasive_gate_clear(PERVASIVE_DEV_SDIF(bus), 1);
}

void pervasive_reset_exit_sdif(int bus)
{
	pervasive_reset_clear(PERVASIVE_DEV_SDIF(bus), 1);
}

void pervasive_reset_enter_sdif(int bus)
{
	pervasive_reset_set(PERVASIVE_DEV_SDIF(bus), 1);
}

void pervasive_dsi_set_pixelclock(int bus, int pixelclock)
{
	volatile uint32_t *regs = PERVASIVE_BASECLK_DSI_REGS(bus);
	const struct pervasive_pixel_clock *clock =
		pervasive_find_pixel_clock(pixelclock);

	/* Hold the output and the dividers in reset */
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET, 1);
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET, 1);
	pervasive_reg_read(regs, PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET);
	dsb();

	/* Set up the PLL, and let it run if this clock uses it */
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_PLL_CONFIG,
			    clock->pll_config);
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET, 1);
	pervasive_reg_read(regs, PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET);
	dsb();

	if (clock->pll_config & PERVASIVE_PIXEL_CLOCK_PLL_USED) {
		pervasive_reg_write(
			regs, PERVASIVE_PIXEL_CLOCK_REG_PLL_COEFFICIENT(0),
			clock->pll_coefficient[0]);
		pervasive_reg_write(
			regs, PERVASIVE_PIXEL_CLOCK_REG_PLL_COEFFICIENT(1),
			clock->pll_coefficient[1]);
		pervasive_reg_write(
			regs, PERVASIVE_PIXEL_CLOCK_REG_PLL_COEFFICIENT(2),
			clock->pll_coefficient[2]);
		pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET,
				    0);
		pervasive_reg_read(regs, PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET);
		dsb();

		udelay(1000);
	}

	/* Set the dividers and the source, then release them and the output */
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_DIVIDER(0),
			    clock->divider[0]);
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_DIVIDER(1),
			    clock->divider[1]);
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_DIVIDER(2),
			    clock->divider[2]);
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_SOURCE,
			    clock->source);
	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET, 0);
	pervasive_reg_read(regs, PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET);
	dsb();

	udelay(1000);

	pervasive_reg_write(regs, PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET, 0);
	pervasive_reg_read(regs, PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET);
	dsb();
}

void pervasive_dsi_control_clear(int bus)
{
	volatile uint32_t *pervasive_misc_regs =
		(void *)PERVASIVE_MISC_BASE_ADDR;

	if (bus)
		pervasive_reg_write(pervasive_misc_regs,
				    PERVASIVE_MISC_REG_DSI1_CONTROL, 0);
	else
		pervasive_reg_write(pervasive_misc_regs,
				    PERVASIVE_MISC_REG_DSI0_CONTROL, 0);

	dmb();
}

void pervasive_dsi_control_set(int bus)
{
	volatile uint32_t *pervasive_misc_regs =
		(void *)PERVASIVE_MISC_BASE_ADDR;

	if (bus)
		pervasive_reg_write(pervasive_misc_regs,
				    PERVASIVE_MISC_REG_DSI1_CONTROL, 1);
	else
		pervasive_reg_write(pervasive_misc_regs,
				    PERVASIVE_MISC_REG_DSI0_CONTROL, 1);

	dmb();
}

void pervasive_cec_clock_out_set_enabled(bool enable)
{
	*(volatile uint32_t *)PERVASIVE_BASECLK_CEC_CLOCK_OUT = enable;
	dmb();
}

int pervasive_msif_get_card_insert_state(void)
{
	return read32(PERVASIVE2_BASE_ADDR + PERVASIVE2_REG_MSIF_CARD_INSERT) &
	       1;
}

uint32_t pervasive_msif_clear_interrupt(void)
{
	uint32_t val;
	volatile uint32_t *pervasive2_regs = (void *)PERVASIVE2_BASE_ADDR;

	val = pervasive_reg_read(pervasive2_regs,
				 PERVASIVE2_REG_MSIF_INTERRUPT);
	pervasive_reg_write(pervasive2_regs, PERVASIVE2_REG_MSIF_INTERRUPT,
			    val);
	pervasive_reg_read(pervasive2_regs, PERVASIVE2_REG_MSIF_INTERRUPT);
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

void pervasive_sdif_set_config(int bus, uint32_t value)
{
	if ((bus < 4) && ((value & 0xfffff8ff) == 0)) {
		write32(value, PERVASIVE_MISC_BASE_ADDR +
				       PERVASIVE_MISC_REG_SDIF_CONFIG(bus));
		dmb();
	}
}

void pervasive_sdif_set_1v8(int bus, uint32_t value)
{
	if ((bus < 4) && (value < 2)) {
		uint32_t tmp = read32(PERVASIVE_MISC_BASE_ADDR +
				      PERVASIVE_MISC_REG_SDIF_VOLTAGE);
		tmp &= ~(1 << (bus & 0xff));
		tmp |= value << (bus & 0xff);
		write32(tmp, PERVASIVE_MISC_BASE_ADDR +
				     PERVASIVE_MISC_REG_SDIF_VOLTAGE);
		dmb();
	}
}

void pervasive_sdif_set_mode(int bus, uint32_t value)
{
	if ((bus < 4) && (value < 7)) {
		uint32_t tmp = read32(PERVASIVE_MISC_BASE_ADDR +
				      PERVASIVE_MISC_REG_SDIF_MODE);
		tmp &= ~(7 << ((bus << 3) & 0xff));
		tmp |= value << ((bus << 3) & 0xff);
		write32(tmp, PERVASIVE_MISC_BASE_ADDR +
				     PERVASIVE_MISC_REG_SDIF_MODE);
		dmb();
	}
}
