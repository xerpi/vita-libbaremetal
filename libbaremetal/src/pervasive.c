#include <stddef.h>
#include "pervasive.h"
#include "pervasive_data.h"
#include "timer.h"
#include "utils.h"

#define PERVASIVE_RESET_BASE_ADDR   0xE3101000
#define PERVASIVE_GATE_BASE_ADDR    0xE3102000
#define PERVASIVE_BASECLK_BASE_ADDR 0xE3103000
#define PERVASIVE_MISC_BASE_ADDR    0xE3100000
#define PERVASIVE2_BASE_ADDR	    0xE3110000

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
