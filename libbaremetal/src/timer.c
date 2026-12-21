/* SPDX-License-Identifier: MIT */
#include "timer.h"
#include "utils.h"

/* The last long timer of the SoC, which the boot loader leaves running */
#define TIMER_BASE ((void *)0xE20B6000)

#define TIMER_REG_COUNT_LO   0x00
#define TIMER_REG_COUNT_HI   0x04
#define TIMER_REG_COMPARE_LO 0x08
#define TIMER_REG_COMPARE_HI 0x0C
#define TIMER_REG_CONTROL    0x1C

/* Bits 31 to 24 the prescaler, 23 to 20 the input clock: 1 MHz */
#define TIMER_CONTROL_1MHZ    0x2F345008
#define TIMER_CONTROL_RUNNING BIT(0)
#define TIMER_CONTROL_START   (TIMER_CONTROL_RUNNING | BIT(2))

/* A compare value the count never reaches, so no interrupt */
#define TIMER_COMPARE_NEVER 0xFFFFFFFF

static void timer_start(void)
{
	write32(TIMER_CONTROL_1MHZ, TIMER_BASE + TIMER_REG_CONTROL);
	write32(0, TIMER_BASE + TIMER_REG_COUNT_LO);
	write32(0, TIMER_BASE + TIMER_REG_COUNT_HI);
	write32(TIMER_COMPARE_NEVER, TIMER_BASE + TIMER_REG_COMPARE_LO);
	write32(TIMER_COMPARE_NEVER, TIMER_BASE + TIMER_REG_COMPARE_HI);
	write32(TIMER_CONTROL_1MHZ | TIMER_CONTROL_START,
		TIMER_BASE + TIMER_REG_CONTROL);
	dsb();
}

uint32_t timer_get_us(void)
{
	if (!(read32(TIMER_BASE + TIMER_REG_CONTROL) & TIMER_CONTROL_RUNNING))
		timer_start();

	return read32(TIMER_BASE + TIMER_REG_COUNT_LO);
}

void udelay(uint32_t us)
{
	const uint32_t start = timer_get_us();

	while (timer_get_us() - start < us)
		;
}
