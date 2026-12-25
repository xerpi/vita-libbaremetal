/* SPDX-License-Identifier: MIT */
#include "timer.h"
#include "timer_regs.h"
#include "utils.h"

/* It normally runs already when a payload starts, as a 1 MHz counter */
#define TIMER_BASE TIMER_LONG_BASE(5)

/* 48 MHz / 48. The events are not used */
#define TIMER_CONTROL_1MHZ                                                     \
	(FIELD_PREP(TIMER_CONTROL_PRESCALER_MASK, 48 - 1) |                    \
	 FIELD_PREP(TIMER_CONTROL_INPUT_MASK, TIMER_INPUT_48M) |               \
	 FIELD_PREP(TIMER_CONTROL_START_EVENT_MASK, TIMER_INPUT_DSI0_FRAME) |  \
	 FIELD_PREP(TIMER_CONTROL_CAPTURE_EVENT_MASK, TIMER_INPUT_DSI0_LINE) | \
	 TIMER_CONTROL_COMPARE_ENABLE)

/* A compare value the count never reaches, so no interrupt */
#define TIMER_COMPARE_NEVER 0xFFFFFFFF

static void timer_start(void)
{
	write32(TIMER_CONTROL_1MHZ, TIMER_BASE + TIMER_LONG_REG_CONTROL);
	write32(0, TIMER_BASE + TIMER_LONG_REG_COUNT_LO);
	write32(0, TIMER_BASE + TIMER_LONG_REG_COUNT_HI);
	write32(TIMER_COMPARE_NEVER, TIMER_BASE + TIMER_LONG_REG_COMPARE_LO);
	write32(TIMER_COMPARE_NEVER, TIMER_BASE + TIMER_LONG_REG_COMPARE_HI);
	write32(TIMER_CONTROL_1MHZ | TIMER_CONTROL_ENABLE |
			TIMER_CONTROL_COMPARE_INTERRUPT,
		TIMER_BASE + TIMER_LONG_REG_CONTROL);
	dsb();
}

uint32_t timer_get_us(void)
{
	if (!(read32(TIMER_BASE + TIMER_LONG_REG_CONTROL) &
	      TIMER_CONTROL_ENABLE)) {
		timer_start();
	}

	return read32(TIMER_BASE + TIMER_LONG_REG_COUNT_LO);
}

void udelay(uint32_t us)
{
	const uint32_t start = timer_get_us();

	while (timer_get_us() - start < us)
		;
}
