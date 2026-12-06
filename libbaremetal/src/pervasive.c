#include <stddef.h>
#include "pervasive.h"
#include "pervasive_data.h"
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

#define PERVASIVE_MISC_REG_SOC_REVISION	    0x000
#define PERVASIVE_MISC_REG_SDIF_UNK110(bus) (0x110 + 4 * (bus))
#define PERVASIVE_MISC_REG_SDIF_UNK124	    0x124
#define PERVASIVE_MISC_REG_DSI0_UNK	    0x140
#define PERVASIVE_MISC_REG_DSI1_UNK	    0x148
#define PERVASIVE_MISC_REG_SDIF_UNK310	    0x310

#define PERVASIVE_BASECLK_REG_MSIF     0x0B0
#define PERVASIVE_BASECLK_REG_DSI(bus) (0x180 - (bus) * 0x80)
#define PERVASIVE_BASECLK_REG_HDMI     0x1D0

/* Registers in each DSI base clock block */
#define PERVASIVE_BASECLK_DSI_REG_UNK00 0x00
#define PERVASIVE_BASECLK_DSI_REG_UNK04 0x04
#define PERVASIVE_BASECLK_DSI_REG_UNK08 0x08
#define PERVASIVE_BASECLK_DSI_REG_UNK20 0x20
#define PERVASIVE_BASECLK_DSI_REG_UNK24 0x24
#define PERVASIVE_BASECLK_DSI_REG_UNK30 0x30
#define PERVASIVE_BASECLK_DSI_REG_UNK34 0x34
#define PERVASIVE_BASECLK_DSI_REG_UNK38 0x38
#define PERVASIVE_BASECLK_DSI_REG_UNK40 0x40
#define PERVASIVE_BASECLK_DSI_REG_UNK44 0x44
#define PERVASIVE_BASECLK_DSI_REG_UNK48 0x48

/* Bit 4 of UNK24 selects the extra setup from the timing subinfo */
#define PERVASIVE_BASECLK_DSI_UNK24_SUBINFO BIT(4)

#define PERVASIVE2_REG_MSIF_CARD_INSERT 0xF40
#define PERVASIVE2_REG_MSIF_UNK		0xF44

#define PERVASIVE_BASECLK_MSIF \
	((void *)(PERVASIVE_BASECLK_BASE_ADDR + PERVASIVE_BASECLK_REG_MSIF))
#define PERVASIVE_BASECLK_DSI_REGS(bus) \
	((void *)(PERVASIVE_BASECLK_BASE_ADDR + PERVASIVE_BASECLK_REG_DSI(bus)))
#define PERVASIVE_BASECLK_HDMI_CLOCK \
	((void *)(PERVASIVE_BASECLK_BASE_ADDR + PERVASIVE_BASECLK_REG_HDMI))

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
	volatile uint32_t *baseclk_dsi_regs = PERVASIVE_BASECLK_DSI_REGS(bus);
	const struct pervasive_dsi_timing_info *timing_info =
		pervasive_get_dsi_timing_info_for_pixelclock(pixelclock);

	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK08,
			    1);
	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK04,
			    1);
	pervasive_reg_read(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK04);
	dsb();

	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK24,
			    timing_info->baseclk_0x24_value);
	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK00,
			    1);
	pervasive_reg_read(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK00);
	dsb();

	if (timing_info->baseclk_0x24_value &
	    PERVASIVE_BASECLK_DSI_UNK24_SUBINFO) {
		const struct pervasive_dsi_timing_subinfo *timing_subinfo =
			timing_info->subinfo;

		pervasive_reg_write(baseclk_dsi_regs,
				    PERVASIVE_BASECLK_DSI_REG_UNK30,
				    timing_subinfo->unk00);
		pervasive_reg_write(baseclk_dsi_regs,
				    PERVASIVE_BASECLK_DSI_REG_UNK34,
				    timing_subinfo->unk04);
		pervasive_reg_write(baseclk_dsi_regs,
				    PERVASIVE_BASECLK_DSI_REG_UNK38,
				    timing_subinfo->unk08);
		pervasive_reg_write(baseclk_dsi_regs,
				    PERVASIVE_BASECLK_DSI_REG_UNK00, 0);
		pervasive_reg_read(baseclk_dsi_regs,
				   PERVASIVE_BASECLK_DSI_REG_UNK00);
		dsb();

		delay(1000);
	}

	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK40,
			    timing_info->unk0C);
	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK44,
			    timing_info->unk10);
	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK48,
			    timing_info->unk14);
	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK20,
			    timing_info->unk04);
	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK04,
			    0);
	pervasive_reg_read(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK04);
	dsb();

	delay(1000);

	pervasive_reg_write(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK08,
			    0);
	pervasive_reg_read(baseclk_dsi_regs, PERVASIVE_BASECLK_DSI_REG_UNK08);
	dsb();
}

void pervasive_dsi_misc_unk_enable(int bus)
{
	volatile uint32_t *pervasive_misc_regs =
		(void *)PERVASIVE_MISC_BASE_ADDR;

	if (bus)
		pervasive_reg_write(pervasive_misc_regs,
				    PERVASIVE_MISC_REG_DSI1_UNK, 0);
	else
		pervasive_reg_write(pervasive_misc_regs,
				    PERVASIVE_MISC_REG_DSI0_UNK, 0);

	dmb();
}

void pervasive_dsi_misc_unk_disable(int bus)
{
	volatile uint32_t *pervasive_misc_regs =
		(void *)PERVASIVE_MISC_BASE_ADDR;

	if (bus)
		pervasive_reg_write(pervasive_misc_regs,
				    PERVASIVE_MISC_REG_DSI1_UNK, 1);
	else
		pervasive_reg_write(pervasive_misc_regs,
				    PERVASIVE_MISC_REG_DSI0_UNK, 1);

	dmb();
}

void pervasive_hdmi_clock_set_enabled(bool enable)
{
	*(volatile uint32_t *)PERVASIVE_BASECLK_HDMI_CLOCK = enable;
	dmb();
}

int pervasive_msif_get_card_insert_state(void)
{
	return read32(PERVASIVE2_BASE_ADDR + PERVASIVE2_REG_MSIF_CARD_INSERT) &
	       1;
}

uint32_t pervasive_msif_unk(void)
{
	uint32_t val;
	volatile uint32_t *pervasive2_regs = (void *)PERVASIVE2_BASE_ADDR;

	val = pervasive_reg_read(pervasive2_regs, PERVASIVE2_REG_MSIF_UNK);
	pervasive_reg_write(pervasive2_regs, PERVASIVE2_REG_MSIF_UNK, val);
	pervasive_reg_read(pervasive2_regs, PERVASIVE2_REG_MSIF_UNK);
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
		write32(value, PERVASIVE_MISC_BASE_ADDR +
				       PERVASIVE_MISC_REG_SDIF_UNK110(bus));
		dmb();
	}
}

void pervasive_sdif_misc_0x124(int bus, uint32_t value)
{
	if ((bus < 4) && (value < 2)) {
		uint32_t tmp = read32(PERVASIVE_MISC_BASE_ADDR +
				      PERVASIVE_MISC_REG_SDIF_UNK124);
		tmp &= ~(1 << (bus & 0xff));
		tmp |= value << (bus & 0xff);
		write32(tmp, PERVASIVE_MISC_BASE_ADDR +
				     PERVASIVE_MISC_REG_SDIF_UNK124);
		dmb();
	}
}

void pervasive_sdif_misc_0x310(int bus, uint32_t value)
{
	if ((bus < 4) && (value < 7)) {
		uint32_t tmp = read32(PERVASIVE_MISC_BASE_ADDR +
				      PERVASIVE_MISC_REG_SDIF_UNK310);
		tmp &= ~(7 << ((bus << 3) & 0xff));
		tmp |= value << ((bus << 3) & 0xff);
		write32(tmp, PERVASIVE_MISC_BASE_ADDR +
				     PERVASIVE_MISC_REG_SDIF_UNK310);
		dmb();
	}
}
