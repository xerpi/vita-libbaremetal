/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include "pervasive.h"
#include "timer.h"
#include "utils.h"

#define PERVASIVE_RESET_BASE   ((void *)0xE3101000)
#define PERVASIVE_GATE_BASE    ((void *)0xE3102000)
#define PERVASIVE_BASECLK_BASE ((void *)0xE3103000)
#define PERVASIVE_MISC_BASE    ((void *)0xE3100000)
#define PERVASIVE2_BASE	       ((void *)0xE3110000)

/* Buses and ports with their own registers in the misc block */
#define PERVASIVE_USB_BUSES  3
#define PERVASIVE_SDIF_PORTS 4

#define PERVASIVE_DEV_DSI(port)	 (PERVASIVE_DEV_DSI0 + (port))
#define PERVASIVE_DEV_SDIF(port) (PERVASIVE_DEV_SDIF0 + (port))
#define PERVASIVE_DEV_USB(port)	 (PERVASIVE_DEV_USB0 + (port))
#define PERVASIVE_DEV_SPI(port)	 (PERVASIVE_DEV_SPI0 + (port))
#define PERVASIVE_DEV_I2C(port)	 (PERVASIVE_DEV_I2C0 + (port))
#define PERVASIVE_DEV_UART(port) (PERVASIVE_DEV_UART0 + (port))

#define PERVASIVE_MISC_REG_SOC_REVISION	  0x000
#define PERVASIVE_MISC_REG_USB_MODE(port) (0x084 + 4 * (port)) /* Bit 0 */
#define PERVASIVE_MISC_REG_USB_PORT_CONTROL \
	0x17C /* 2 bits per port, at port * 2 */
#define PERVASIVE_MISC_REG_SDIF_CONFIG(port) \
	(0x110 + 4 * (port))			       /* Bits 8 to 10 */
#define PERVASIVE_MISC_REG_SDIF_VOLTAGE		 0x124 /* 1 << port: 1.8 V */
#define PERVASIVE_MISC_REG_DSI0_CONTROL		 0x140
#define PERVASIVE_MISC_REG_DSI1_CONTROL		 0x148
#define PERVASIVE_MISC_REG_USB_PHY_CONFIG0(port) (0x150 + 4 * (port))
#define PERVASIVE_MISC_REG_USB_PHY_CONFIG1(port) (0x15C + 4 * (port))
#define PERVASIVE_MISC_REG_SDIF_MODE 0x310 /* 3 bits per port, at port * 8 */

#define PERVASIVE_SDIF_CONFIG_MASK	   0x700
#define PERVASIVE_SDIF_VOLTAGE_SHIFT(port) (port)
#define PERVASIVE_SDIF_MODE_SHIFT(port)	   (8 * (port))
#define PERVASIVE_SDIF_MODE_FIELD	   7

/* The msif clock register: the bus mode clock, and the faster source */
#define PERVASIVE_BASECLK_MSIF_CLOCK_MASK 0x3
#define PERVASIVE_BASECLK_MSIF_FAST	  BIT(16)

#define PERVASIVE_USB_PORT_CONTROL_SHIFT(port) (2 * (port))
#define PERVASIVE_USB_PORT_CONTROL_FIELD       3

#define PERVASIVE_BASECLK_REG_MSIF	    0x0B0
#define PERVASIVE_BASECLK_REG_DSI(port)	    (0x180 - (port) * 0x80)
#define PERVASIVE_BASECLK_REG_CEC_CLOCK_OUT 0x1D0

/* Registers in each DSI pixel clock block */
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET	     0x00
#define PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET	     0x04
#define PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET	     0x08
#define PERVASIVE_PIXEL_CLOCK_REG_SOURCE	     0x20
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_CONFIG	     0x24
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_COEFFICIENT(n) (0x30 + 4 * (n))
#define PERVASIVE_PIXEL_CLOCK_REG_DIVIDER(n)	     (0x40 + 4 * (n))

#define PERVASIVE2_REG_USB_PHY_READY	0xF30 /* 1 << port */
#define PERVASIVE2_REG_USB_VBUS		0xF50 /* 1 << port */
#define PERVASIVE2_REG_MSIF_CARD_INSERT 0xF40
#define PERVASIVE2_REG_MSIF_INTERRUPT 0xF44 /* Bit 0 removed, bit 1 inserted */

#define PERVASIVE_PIXEL_CLOCK_BASE(port) \
	(PERVASIVE_BASECLK_BASE + PERVASIVE_BASECLK_REG_DSI(port))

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
	PERVASIVE_DEV_USB0 = 36,
	PERVASIVE_DEV_USB1 = 37,
	PERVASIVE_DEV_USB2 = 38,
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

/*
 * Both PLLs of a pixel clock take the same three words:
 *   word 0: N - 1 in bits 7:0, K in bits 10:8, M - 1 in bits 31:16
 *   word 1: D in bits 2:0, P - 1 in bits 15:8
 *   word 2: does not change the frequency
 * K and D are indexes into 1, 2, 3, 4, 5, 6, 8, 10.
 *
 *   first PLL = 27 MHz * N * K / (M * P), or 27 MHz when it is not used
 *   frequency = first PLL * N * K / (M * P) / 4
 *   pixel frequency = frequency / (4, 5, 6 or 7.5), chosen with source 0 to 3
 *
 * D sits inside the loop and does not change the output. The oscillator runs
 * at input * N * K * D / M, from 770 to 1510 MHz in this table. All of this
 * was measured on a PS TV with the hardware timers.
 */

/* First PLL, shared by the clocks below */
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

/* Pixel clocks: PLL setup, source, dividers, and the frequency and pixel frequency in MHz */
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

	/* Hold the output and the dividers in reset */
	write32(1, base + PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET);
	write32(1, base + PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET);
	read32(base + PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET);
	dsb();

	/* Set up the PLL, and let it run if this clock uses it */
	write32(clock->pll_config, base + PERVASIVE_PIXEL_CLOCK_REG_PLL_CONFIG);
	write32(1, base + PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET);
	read32(base + PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET);
	dsb();

	if (clock->pll_config & PERVASIVE_PIXEL_CLOCK_PLL_USED) {
		write32(clock->pll_coefficient[0],
			base + PERVASIVE_PIXEL_CLOCK_REG_PLL_COEFFICIENT(0));
		write32(clock->pll_coefficient[1],
			base + PERVASIVE_PIXEL_CLOCK_REG_PLL_COEFFICIENT(1));
		write32(clock->pll_coefficient[2],
			base + PERVASIVE_PIXEL_CLOCK_REG_PLL_COEFFICIENT(2));
		write32(0, base + PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET);
		read32(base + PERVASIVE_PIXEL_CLOCK_REG_PLL_RESET);
		dsb();

		udelay(1000);
	}

	/* Set the dividers and the source, then release them and the output */
	write32(clock->divider[0], base + PERVASIVE_PIXEL_CLOCK_REG_DIVIDER(0));
	write32(clock->divider[1], base + PERVASIVE_PIXEL_CLOCK_REG_DIVIDER(1));
	write32(clock->divider[2], base + PERVASIVE_PIXEL_CLOCK_REG_DIVIDER(2));
	write32(clock->source, base + PERVASIVE_PIXEL_CLOCK_REG_SOURCE);
	write32(0, base + PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET);
	read32(base + PERVASIVE_PIXEL_CLOCK_REG_DIVIDER_RESET);
	dsb();

	udelay(1000);

	write32(0, base + PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET);
	read32(base + PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET);
	dsb();
}

void pervasive_dsi_control_clear(int port)
{
	if (port) {
		write32(0,
			PERVASIVE_MISC_BASE + PERVASIVE_MISC_REG_DSI1_CONTROL);
	} else {
		write32(0,
			PERVASIVE_MISC_BASE + PERVASIVE_MISC_REG_DSI0_CONTROL);
	}

	dmb();
}

void pervasive_dsi_control_set(int port)
{
	if (port) {
		write32(1,
			PERVASIVE_MISC_BASE + PERVASIVE_MISC_REG_DSI1_CONTROL);
	} else {
		write32(1,
			PERVASIVE_MISC_BASE + PERVASIVE_MISC_REG_DSI0_CONTROL);
	}

	dmb();
}

void pervasive_cec_clock_out_set_enabled(bool enable)
{
	write32(enable,
		PERVASIVE_BASECLK_BASE + PERVASIVE_BASECLK_REG_CEC_CLOCK_OUT);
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
