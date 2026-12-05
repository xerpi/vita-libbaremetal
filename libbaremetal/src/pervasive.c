#include <stddef.h>
#include "pervasive.h"
#include "pervasive_data.h"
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

static inline void pervasive_gate_set(uint32_t offset, uint32_t mask)
{
	pervasive_mask_or(PERVASIVE_GATE_BASE_ADDR + offset, mask);
}

static inline void pervasive_gate_clear(uint32_t offset, uint32_t mask)
{
	pervasive_mask_and_not(PERVASIVE_GATE_BASE_ADDR + offset, mask);
}

static inline void pervasive_reset_set(uint32_t offset, uint32_t mask)
{
	pervasive_mask_or(PERVASIVE_RESET_BASE_ADDR + offset, mask);
}

static inline void pervasive_reset_clear(uint32_t offset, uint32_t mask)
{
	pervasive_mask_and_not(PERVASIVE_RESET_BASE_ADDR + offset, mask);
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
	pervasive_gate_set(0x120 + 4 * bus, 1);
}

void pervasive_reset_exit_uart(int bus)
{
	pervasive_reset_clear(0x120 + 4 * bus, 1);
}

void pervasive_clock_enable_gpio(void)
{
	pervasive_gate_set(0x100, 1);
}

void pervasive_reset_exit_gpio(void)
{
	pervasive_reset_clear(0x100, 1);
}

void pervasive_clock_enable_i2c(int bus)
{
	pervasive_gate_set(0x110 + 4 * bus, 1);
}

void pervasive_reset_exit_i2c(int bus)
{
	pervasive_reset_clear(0x110 + 4 * bus, 1);
}

void pervasive_clock_enable_spi(int bus)
{
	pervasive_gate_set(0x104 + 4 * bus, 1);
}

void pervasive_clock_disable_spi(int bus)
{
	pervasive_gate_clear(0x104 + 4 * bus, 1);
}

void pervasive_reset_exit_spi(int bus)
{
	pervasive_reset_clear(0x104 + 4 * bus, 1);
}

void pervasive_clock_enable_dsi(int bus, int value)
{
	pervasive_gate_set(0x80 + 4 * bus, value);
}

void pervasive_reset_exit_dsi(int bus, int value)
{
	pervasive_reset_clear(0x80 + 4 * bus, value);
}

void pervasive_clock_enable_msif(void)
{
	pervasive_gate_set(0xB0, 1);
}

void pervasive_clock_disable_msif(void)
{
	pervasive_gate_clear(0xB0, 1);
}

void pervasive_reset_exit_msif(void)
{
	pervasive_reset_clear(0xB0, 1);
}

void pervasive_reset_enter_msif(void)
{
	pervasive_reset_set(0xB0, 1);
}

void pervasive_clock_enable_sdif(int bus)
{
	pervasive_gate_set(0xA0 + 4 * bus, 1);
}

void pervasive_clock_disable_sdif(int bus)
{
	pervasive_gate_clear(0xA0 + 4 * bus, 1);
}

void pervasive_reset_exit_sdif(int bus)
{
	pervasive_reset_clear(0xA0 + 4 * bus, 1);
}

void pervasive_reset_enter_sdif(int bus)
{
	pervasive_gate_set(0xA0 + 4 * bus, 1);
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
