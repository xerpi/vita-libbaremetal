/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include "pervasive.h"
#include "pervasive_regs.h"
#include "timer.h"
#include "utils.h"

/* Buses and ports with their own registers in the misc block */
#define PERVASIVE_USB_BUSES  3
#define PERVASIVE_SDIF_PORTS 4

#define PERVASIVE_DEV_DSI(port)	 (PERVASIVE_DEV_DSI0 + (port))
#define PERVASIVE_DEV_SDIF(port) (PERVASIVE_DEV_SDIF0 + (port))
#define PERVASIVE_DEV_USB(port)	 (PERVASIVE_DEV_USB0 + (port))
#define PERVASIVE_DEV_SPI(port)	 (PERVASIVE_DEV_SPI0 + (port))
#define PERVASIVE_DEV_I2C(port)	 (PERVASIVE_DEV_I2C0 + (port))
#define PERVASIVE_DEV_UART(port) (PERVASIVE_DEV_UART0 + (port))

#define PERVASIVE_SDIF_VOLTAGE_SHIFT(port) (port)
#define PERVASIVE_SDIF_MODE_SHIFT(port)	   (8 * (port))
#define PERVASIVE_SDIF_MODE_FIELD	   7

#define PERVASIVE_USB_PORT_CONTROL_SHIFT(port) (2 * (port))
#define PERVASIVE_USB_PORT_CONTROL_FIELD       3

#define PERVASIVE_PIXEL_CLOCK_BASE(port) \
	(PERVASIVE_BASECLK_BASE + PERVASIVE_BASECLK_REG_DSI(port))

struct pervasive_pixel_clock {
	uint32_t input;	       /* PERVASIVE_PIXEL_CLOCK_INPUT_* */
	uint32_t divider;      /* PERVASIVE_PIXEL_CLOCK_DIVIDER_* */
	const uint32_t *pll_a; /* 3 words */
	uint32_t pll_b[3];
	double frequency;	/* PLL B / 4, in MHz */
	double pixel_frequency; /* MHz */
};

struct pervasive_pixel_clock_entry {
	uint32_t pixelclock; /* 100 Hz units */
	const struct pervasive_pixel_clock *clock;
};

/*
 * PLL A = 27 MHz * N * K / (M * P), or 27 MHz when it is not used
 * frequency = PLL A * N * K / (M * P) / 4, with the values of PLL B
 * pixel frequency = frequency / divider
 *
 * The oscillators run at input * N * K * D / M, from 770 to 1510 MHz in this table.
 * All of this was measured on a PS TV with the hardware timers. The fields of the
 * words are in pervasive_regs.h, the fourth word stays 0.
 */

/* PLL A, shared by the clocks below */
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

/*
 * Two clocks had wrong MHz values in this table. Build with
 * PERVASIVE_OLD_PIXEL_CLOCK_MHZ to get those back, the register values are the
 * same either way.
 */
#ifdef PERVASIVE_OLD_PIXEL_CLOCK_MHZ
#define PERVASIVE_MHZ_1350000 270.0, 54.0
#define PERVASIVE_MHZ_2356363 216.0, 36.0
#else
#define PERVASIVE_MHZ_1350000 135.0, 27.0
#define PERVASIVE_MHZ_2356363 235.63636, 39.27273
#endif

/* Pixel clocks: input, divider, both PLLs, and the frequency and pixel frequency in MHz */
static const struct pervasive_pixel_clock pervasive_pixel_clock_1006301 = {0x10, 0, pervasive_pll_0, {0xC0060, 1, 0x10000301}, 100.73077392578125, 25.182693481445312};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1080000 = {0, 0, pervasive_pll_1, {0xF, 2, 0x4180301}, 108.0, 27.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1258741 = {0x10, 1, pervasive_pll_2, {0xA014F, 0x200, 0x10000301}, 125.8741226196289, 25.174823760986328};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1350000 = {0, 1, pervasive_pll_1, {0x27, 0x100, 0x4180301}, PERVASIVE_MHZ_1350000};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1558442 = {0x10, 0, pervasive_pll_3, {0x140713, 0x100, 0x10000301}, 155.84414672851562, 38.961036682128906};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1600000 = {0x10, 0, pervasive_pll_4, {0x2001F, 0x100, 0x4180301}, 160.0, 40.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_1948052 = {0x10, 1, pervasive_pll_5, {0x80163, 0, 0x10000301}, 194.80520629882812, 38.96104049682617};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2000000 = {0x10, 1, pervasive_pll_6, {0x5001F, 0, 0x4180301}, 200.0, 40.0};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2243100 = {0x10, 2, pervasive_pll_7, {0x1001F, 0, 0x4180301}, 224.3076934814453, 37.38461685180664};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2298462 = {0x10, 2, pervasive_pll_8, {0xC005F, 0, 0x4180301}, 229.84616088867188, 38.30769348144531};
static const struct pervasive_pixel_clock pervasive_pixel_clock_2356363 = {0x10, 2, pervasive_pll_9, {0x9004F, 0, 0x8100301}, PERVASIVE_MHZ_2356363};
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

/* The asm stores through addr, cppcheck cannot see it */
/* cppcheck-suppress constParameterPointer */
static inline void pervasive_mask_or(volatile void *addr, uint32_t val)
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

/* The asm stores through addr, cppcheck cannot see it */
/* cppcheck-suppress constParameterPointer */
static inline void pervasive_mask_and_not(volatile void *addr, uint32_t val)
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
	pervasive_mask_or(PERVASIVE_GATE_BASE + 4 * dev, mask);
}

static inline void pervasive_gate_clear(uint32_t dev, uint32_t mask)
{
	pervasive_mask_and_not(PERVASIVE_GATE_BASE + 4 * dev, mask);
}

static inline void pervasive_reset_set(uint32_t dev, uint32_t mask)
{
	pervasive_mask_or(PERVASIVE_RESET_BASE + 4 * dev, mask);
}

static inline void pervasive_reset_clear(uint32_t dev, uint32_t mask)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE + 4 * dev, mask);
}

/* The gates are in the order of the addresses, and port 5 is in front of port 4 */
static uint32_t pervasive_i2s_dev(int port)
{
	switch (port) {
	case 4:
		return PERVASIVE_DEV_I2S4;
	case 5:
		return PERVASIVE_DEV_I2S5;
	default:
		return PERVASIVE_DEV_I2S0 + port;
	}
}

static const struct pervasive_pixel_clock *pervasive_find_pixel_clock(
	uint32_t pixelclock)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(pervasive_pixel_clocks); i++)
		if (pervasive_pixel_clocks[i].pixelclock == pixelclock)
			return pervasive_pixel_clocks[i].clock;

	return nullptr;
}

uint32_t pervasive_get_soc_revision(void)
{
	return read32(PERVASIVE_MISC_BASE + PERVASIVE_MISC_REG_SOC_REVISION);
}

void pervasive_uart_clock_enable(int port)
{
	pervasive_gate_set(PERVASIVE_DEV_UART(port), 1);
}

void pervasive_uart_reset_disable(int port)
{
	pervasive_reset_clear(PERVASIVE_DEV_UART(port), 1);
}

void pervasive_gpio_clock_enable(void)
{
	pervasive_gate_set(PERVASIVE_DEV_GPIO, 1);
}

void pervasive_gpio_reset_disable(void)
{
	pervasive_reset_clear(PERVASIVE_DEV_GPIO, 1);
}

void pervasive_i2c_clock_enable(int port)
{
	pervasive_gate_set(PERVASIVE_DEV_I2C(port), 1);
}

void pervasive_i2c_reset_disable(int port)
{
	pervasive_reset_clear(PERVASIVE_DEV_I2C(port), 1);
}

void pervasive_spi_clock_enable(int port)
{
	pervasive_gate_set(PERVASIVE_DEV_SPI(port), 1);
}

void pervasive_spi_clock_disable(int port)
{
	pervasive_gate_clear(PERVASIVE_DEV_SPI(port), 1);
}

void pervasive_spi_reset_disable(int port)
{
	pervasive_reset_clear(PERVASIVE_DEV_SPI(port), 1);
}

void pervasive_i2s_clock_enable(int port)
{
	pervasive_gate_set(pervasive_i2s_dev(port), 1);
}

void pervasive_i2s_clock_disable(int port)
{
	pervasive_gate_clear(pervasive_i2s_dev(port), 1);
}

void pervasive_i2s_reset_enable(int port)
{
	pervasive_reset_set(pervasive_i2s_dev(port), 1);
}

void pervasive_i2s_reset_disable(int port)
{
	pervasive_reset_clear(pervasive_i2s_dev(port), 1);
}

void pervasive_spdif_clock_enable(void)
{
	pervasive_gate_set(PERVASIVE_DEV_SPDIF, 1);
}

void pervasive_spdif_clock_disable(void)
{
	pervasive_gate_clear(PERVASIVE_DEV_SPDIF, 1);
}

void pervasive_spdif_reset_enable(void)
{
	pervasive_reset_set(PERVASIVE_DEV_SPDIF, 1);
}

void pervasive_spdif_reset_disable(void)
{
	pervasive_reset_clear(PERVASIVE_DEV_SPDIF, 1);
}

void pervasive_dsi_clock_enable(int port, uint32_t mask)
{
	pervasive_gate_set(PERVASIVE_DEV_DSI(port), mask);
}

void pervasive_dsi_reset_disable(int port, uint32_t mask)
{
	pervasive_reset_clear(PERVASIVE_DEV_DSI(port), mask);
}

void pervasive_dsi_reset_enable(int port, uint32_t mask)
{
	pervasive_reset_set(PERVASIVE_DEV_DSI(port), mask);
}

bool pervasive_dsi_is_running(int port)
{
	const uint32_t gate =
		read32(PERVASIVE_GATE_BASE + 4 * PERVASIVE_DEV_DSI(port));
	const uint32_t reset =
		read32(PERVASIVE_RESET_BASE + 4 * PERVASIVE_DEV_DSI(port));

	return (gate & PERVASIVE_DSI_CLOCK_ALL) == PERVASIVE_DSI_CLOCK_ALL &&
	       !(reset & PERVASIVE_DSI_RESET_ALL);
}

void pervasive_msif_clock_enable(void)
{
	pervasive_gate_set(PERVASIVE_DEV_MSIF, 1);
}

void pervasive_msif_clock_disable(void)
{
	pervasive_gate_clear(PERVASIVE_DEV_MSIF, 1);
}

void pervasive_msif_reset_disable(void)
{
	pervasive_reset_clear(PERVASIVE_DEV_MSIF, 1);
}

void pervasive_msif_reset_enable(void)
{
	pervasive_reset_set(PERVASIVE_DEV_MSIF, 1);
}

void pervasive_sdif_clock_enable(int port)
{
	pervasive_gate_set(PERVASIVE_DEV_SDIF(port), 1);
}

void pervasive_sdif_clock_disable(int port)
{
	pervasive_gate_clear(PERVASIVE_DEV_SDIF(port), 1);
}

void pervasive_sdif_reset_disable(int port)
{
	pervasive_reset_clear(PERVASIVE_DEV_SDIF(port), 1);
}

void pervasive_sdif_reset_enable(int port)
{
	pervasive_reset_set(PERVASIVE_DEV_SDIF(port), 1);
}

bool pervasive_sdif_is_running(int port)
{
	const uint32_t offset = 4 * PERVASIVE_DEV_SDIF(port);

	return (read32(PERVASIVE_GATE_BASE + offset) & 1) &&
	       !(read32(PERVASIVE_RESET_BASE + offset) & 1);
}

void pervasive_usb_clock_enable(int port, uint32_t mask)
{
	pervasive_gate_set(PERVASIVE_DEV_USB(port), mask);
}

void pervasive_usb_clock_disable(int port, uint32_t mask)
{
	pervasive_gate_clear(PERVASIVE_DEV_USB(port), mask);
}

void pervasive_usb_reset_enable(int port, uint32_t mask)
{
	pervasive_reset_set(PERVASIVE_DEV_USB(port), mask);
}

void pervasive_usb_reset_disable(int port, uint32_t mask)
{
	pervasive_reset_clear(PERVASIVE_DEV_USB(port), mask);
}

void pervasive_usb_set_mode(int port, uint32_t value)
{
	if ((port < PERVASIVE_USB_BUSES) &&
	    (value <= PERVASIVE_USB_MODE_DEVICE)) {
		write32(value, PERVASIVE_MISC_BASE +
				       PERVASIVE_MISC_REG_USB_MODE(port));
		dmb();
	}
}

void pervasive_usb_set_port_control(int port, uint32_t value)
{
	if ((port < PERVASIVE_USB_BUSES) &&
	    (value <= PERVASIVE_USB_PORT_CONTROL_FIELD)) {
		clrsetbits32(PERVASIVE_MISC_BASE +
				     PERVASIVE_MISC_REG_USB_PORT_CONTROL,
			     PERVASIVE_USB_PORT_CONTROL_FIELD
				     << PERVASIVE_USB_PORT_CONTROL_SHIFT(port),
			     value << PERVASIVE_USB_PORT_CONTROL_SHIFT(port));
		dmb();
	}
}

void pervasive_usb_set_phy_config(int port, uint32_t config0, uint32_t config1)
{
	if (port < PERVASIVE_USB_BUSES) {
		write32(config0,
			PERVASIVE_MISC_BASE +
				PERVASIVE_MISC_REG_USB_PHY_CONFIG0(port));
		write32(config1,
			PERVASIVE_MISC_BASE +
				PERVASIVE_MISC_REG_USB_PHY_CONFIG1(port));
		dmb();
	}
}

bool pervasive_usb_phy_ready(int port)
{
	return read32(PERVASIVE2_BASE + PERVASIVE2_REG_USB_PHY_READY) &
	       BIT(port);
}

bool pervasive_usb_vbus(int port)
{
	return read32(PERVASIVE2_BASE + PERVASIVE2_REG_USB_VBUS) & BIT(port);
}

void pervasive_dsi_set_pixel_clock(int port, int pixelclock)
{
	void *base = PERVASIVE_PIXEL_CLOCK_BASE(port);
	const struct pervasive_pixel_clock *clock =
		pervasive_find_pixel_clock(pixelclock);

	/* Hold the output and PLL B in reset */
	write32(1, base + PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET);
	write32(1, base + PERVASIVE_PIXEL_CLOCK_REG_PLL_B_RESET);
	read32(base + PERVASIVE_PIXEL_CLOCK_REG_PLL_B_RESET);
	dsb();

	/* Choose the input, and let PLL A run if this clock uses it */
	write32(clock->input, base + PERVASIVE_PIXEL_CLOCK_REG_INPUT);
	write32(1, base + PERVASIVE_PIXEL_CLOCK_REG_PLL_A_RESET);
	read32(base + PERVASIVE_PIXEL_CLOCK_REG_PLL_A_RESET);
	dsb();

	if (clock->input & PERVASIVE_PIXEL_CLOCK_INPUT_PLL_A) {
		write32(clock->pll_a[0],
			base + PERVASIVE_PIXEL_CLOCK_REG_PLL_A(0));
		write32(clock->pll_a[1],
			base + PERVASIVE_PIXEL_CLOCK_REG_PLL_A(1));
		write32(clock->pll_a[2],
			base + PERVASIVE_PIXEL_CLOCK_REG_PLL_A(2));
		write32(0, base + PERVASIVE_PIXEL_CLOCK_REG_PLL_A_RESET);
		read32(base + PERVASIVE_PIXEL_CLOCK_REG_PLL_A_RESET);
		dsb();

		udelay(1000);
	}

	/* Set PLL B and the divider, then release PLL B and the output */
	write32(clock->pll_b[0], base + PERVASIVE_PIXEL_CLOCK_REG_PLL_B(0));
	write32(clock->pll_b[1], base + PERVASIVE_PIXEL_CLOCK_REG_PLL_B(1));
	write32(clock->pll_b[2], base + PERVASIVE_PIXEL_CLOCK_REG_PLL_B(2));
	write32(clock->divider, base + PERVASIVE_PIXEL_CLOCK_REG_DIVIDER);
	write32(0, base + PERVASIVE_PIXEL_CLOCK_REG_PLL_B_RESET);
	read32(base + PERVASIVE_PIXEL_CLOCK_REG_PLL_B_RESET);
	dsb();

	udelay(1000);

	write32(0, base + PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET);
	read32(base + PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET);
	dsb();
}

void pervasive_dsi_control_clear(int port)
{
	if (port) {
		write32(0, PERVASIVE_MISC_BASE +
				   PERVASIVE_MISC_REG_DSI_CONTROL(1));
	} else {
		write32(0, PERVASIVE_MISC_BASE +
				   PERVASIVE_MISC_REG_DSI_CONTROL(0));
	}

	dmb();
}

void pervasive_dsi_control_set(int port)
{
	if (port) {
		write32(1, PERVASIVE_MISC_BASE +
				   PERVASIVE_MISC_REG_DSI_CONTROL(1));
	} else {
		write32(1, PERVASIVE_MISC_BASE +
				   PERVASIVE_MISC_REG_DSI_CONTROL(0));
	}

	dmb();
}

void pervasive_audio_codec_clock_set_enabled(bool enable)
{
	void *const reg = PERVASIVE_BASECLK_BASE + PERVASIVE_BASECLK_REG_AUDIO;

	if (enable) {
		pervasive_mask_or(reg, PERVASIVE_BASECLK_AUDIO_CODEC_ENABLE);
	} else {
		pervasive_mask_and_not(reg,
				       PERVASIVE_BASECLK_AUDIO_CODEC_ENABLE);
	}
}

void pervasive_cec_clock_out_set_enabled(bool enable)
{
	write32(enable ? PERVASIVE_BASECLK_CEC_6_75M
		       : PERVASIVE_BASECLK_CEC_OFF,
		PERVASIVE_BASECLK_BASE + PERVASIVE_BASECLK_REG_CEC);
	dmb();
}

bool pervasive_msif_card_inserted(void)
{
	return read32(PERVASIVE2_BASE + PERVASIVE2_REG_MSIF_CARD_INSERT) & 1;
}

uint32_t pervasive_msif_clear_interrupt(void)
{
	uint32_t val;

	val = read32(PERVASIVE2_BASE + PERVASIVE2_REG_MSIF_INTERRUPT);
	write32(val, PERVASIVE2_BASE + PERVASIVE2_REG_MSIF_INTERRUPT);
	read32(PERVASIVE2_BASE + PERVASIVE2_REG_MSIF_INTERRUPT);
	dsb();

	return val;
}

void pervasive_msif_set_clock(uint32_t clock)
{
	uint32_t val;

	if ((clock & ~PERVASIVE_MSIF_CLOCK_FAST) >
	    PERVASIVE_MSIF_CLOCK_PARALLEL_8) {
		return;
	}

	if (clock & PERVASIVE_MSIF_CLOCK_FAST)
		val = PERVASIVE_BASECLK_MSIF_FAST;
	else
		val = 0;

	write32((clock & PERVASIVE_BASECLK_MSIF_CLOCK_MASK) | val,
		PERVASIVE_BASECLK_BASE + PERVASIVE_BASECLK_REG_MSIF);
	dmb();
}

void pervasive_sdif_set_config(int port, uint32_t value)
{
	if ((port < PERVASIVE_SDIF_PORTS) &&
	    ((value & ~PERVASIVE_SDIF_CONFIG_MASK) == 0)) {
		write32(value, PERVASIVE_MISC_BASE +
				       PERVASIVE_MISC_REG_SDIF_CONFIG(port));
		dmb();
	}
}

void pervasive_sdif_set_1v8(int port, uint32_t value)
{
	if ((port < PERVASIVE_SDIF_PORTS) && (value < 2)) {
		clrsetbits32(PERVASIVE_MISC_BASE +
				     PERVASIVE_MISC_REG_SDIF_VOLTAGE,
			     1 << PERVASIVE_SDIF_VOLTAGE_SHIFT(port),
			     value << PERVASIVE_SDIF_VOLTAGE_SHIFT(port));
		dmb();
	}
}

void pervasive_sdif_set_mode(int port, uint32_t value)
{
	if ((port < PERVASIVE_SDIF_PORTS) &&
	    (value < PERVASIVE_SDIF_MODE_FIELD)) {
		clrsetbits32(PERVASIVE_MISC_BASE + PERVASIVE_MISC_REG_SDIF_MODE,
			     PERVASIVE_SDIF_MODE_FIELD
				     << PERVASIVE_SDIF_MODE_SHIFT(port),
			     value << PERVASIVE_SDIF_MODE_SHIFT(port));
		dmb();
	}
}
