/* SPDX-License-Identifier: MIT */
#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>
#include "utils.h"

/*
 * The timers of the SoC, next to the private ones of the ARM cores: a global timer
 * with 64 bits, 6 long timers with 64 bits and 8 word timers with 32 bits. All have
 * one gate and one reset, PERVASIVE_DEV_TIMER. Long timer 5 is the 1 MHz counter of
 * timer.c, the other ones are free.
 *
 * Word timer 7 stops by itself soon after its compare interrupt is turned on, likely
 * the secure world takes it. Without that interrupt it works.
 */
#define TIMER_GLOBAL_BASE  ((void *)0xE20B0000)
#define TIMER_LONG_BASE(n) ((void *)(0xE20B1000 + (n) * 0x1000))
#define TIMER_WORD_BASE(n) ((void *)(0xE20B7000 + (n) * 0x1000))
/* The first bus error of the timers, see bus_error.h */
#define TIMER_ERROR_BASE   ((void *)0xE20BF000)

/* Word timers */
#define TIMER_WORD_REG_COMPARE 0x00
#define TIMER_WORD_REG_COUNT   0x04
#define TIMER_WORD_REG_CONTROL 0x08
#define TIMER_WORD_REG_CAPTURE 0x0C
#define TIMER_WORD_REG_STATUS  0x14

/* Long timers. The CPU reads the two halves of a count one after the other */
#define TIMER_LONG_REG_COUNT_LO	  0x00
#define TIMER_LONG_REG_COUNT_HI	  0x04
#define TIMER_LONG_REG_COMPARE_LO 0x08
#define TIMER_LONG_REG_COMPARE_HI 0x0C
#define TIMER_LONG_REG_CAPTURE_LO 0x10
#define TIMER_LONG_REG_CAPTURE_HI 0x14
#define TIMER_LONG_REG_STATUS	  0x18
#define TIMER_LONG_REG_CONTROL	  0x1C

/*
 * Global timer. It counts the Sys Clock, has no interrupt, and of CONTROL only ENABLE
 * and PRESCALER
 */
#define TIMER_GLOBAL_REG_COUNT_LO 0x00
#define TIMER_GLOBAL_REG_COUNT_HI 0x04
#define TIMER_GLOBAL_REG_CONTROL  0x0C

#define TIMER_ERROR_REG_ADDRESS		 0x00
#define TIMER_ERROR_REG_ATTRIBUTE	 0x04
#define TIMER_ERROR_REG_SECURE_ADDRESS	 0x08
#define TIMER_ERROR_REG_SECURE_ATTRIBUTE 0x0C

/* The count goes on from where it is when it is enabled again */
#define TIMER_CONTROL_ENABLE		 BIT(0)
/* Interrupts: the count went from its highest value to 0, or reached COMPARE */
#define TIMER_CONTROL_OVERFLOW_INTERRUPT BIT(1)
#define TIMER_CONTROL_COMPARE_INTERRUPT	 BIT(2) /* Needs COMPARE_ENABLE */
#define TIMER_CONTROL_COMPARE_ENABLE	 BIT(3)
/* Back to 0 at COMPARE, that is the period then. Needs COMPARE_ENABLE */
#define TIMER_CONTROL_COMPARE_RESTART	 BIT(4)
/* Each event of CAPTURE_EVENT copies the count to CAPTURE */
#define TIMER_CONTROL_CAPTURE_ENABLE	 BIT(5)
/* The next event of START_EVENT sets ENABLE */
#define TIMER_CONTROL_EVENT_START	 BIT(6)
/* Each event of START_EVENT sets the count to 0. Needs EVENT_START */
#define TIMER_CONTROL_EVENT_RESTART	 BIT(7)
/* The input clock, and which one for TIMER_INPUT_OTHER */
#define TIMER_CONTROL_OTHER_INPUT_MASK	 GENMASK(10, 8)
#define TIMER_CONTROL_CAPTURE_EVENT_MASK GENMASK(15, 12)
#define TIMER_CONTROL_START_EVENT_MASK	 GENMASK(19, 16)
#define TIMER_CONTROL_INPUT_MASK	 GENMASK(23, 20)
#define TIMER_CONTROL_PRESCALER_MASK	 GENMASK(31, 24) /* Minus 1 */

/*
 * Values of INPUT, all others have no clock. The display ones are also the events of
 * CAPTURE_EVENT and START_EVENT. They come from the timing generator of the DSI port:
 * a line at the end of its active pixels, a frame at the end of its active lines.
 */
#define TIMER_INPUT_SYS_CLOCK	0 /* 222 or 190.29 MHz */
#define TIMER_INPUT_37M		1
#define TIMER_INPUT_OTHER	2
#define TIMER_INPUT_48M		3
#define TIMER_INPUT_DSI0_FRAME	4
#define TIMER_INPUT_DSI0_LINE	5
#define TIMER_INPUT_DSI1_FRAME	8 /* Each field when interlaced */
#define TIMER_INPUT_DSI1_LINE	9
/* Values of OTHER_INPUT */
#define TIMER_OTHER_INPUT_27M	0
#define TIMER_OTHER_INPUT_AUDIO 2 /* 24.576 or 22.5792 MHz, 3 is the same */
#define TIMER_OTHER_INPUT_DSI0_PIXEL 4
#define TIMER_OTHER_INPUT_DSI1_PIXEL 5

/* Set also when the interrupt is off, write 1 to clear */
#define TIMER_STATUS_OVERFLOW BIT(0)
#define TIMER_STATUS_COMPARE  BIT(1) /* Only with COMPARE_ENABLE */

/*
 * Check cond until it holds or timeout_us went by, true as soon as it holds
 * and false on a timeout
 */
#define POLL_UNTIL_US(cond, timeout_us)                               \
	({                                                            \
		uint32_t poll_start_ = timer_get_us();                \
		uint32_t poll_timeout_ = (timeout_us);                \
		bool poll_ok_;                                        \
		while (!(poll_ok_ = (cond)) &&                        \
		       timer_get_us() - poll_start_ <= poll_timeout_) \
			;                                             \
		poll_ok_;                                             \
	})
#define POLL_UNTIL_MS(cond, timeout_ms) POLL_UNTIL_US(cond, (timeout_ms) * 1000)

/* Microseconds from a free running 1 MHz counter, wraps every 71 minutes */
uint32_t timer_get_us(void);

void udelay(uint32_t us);

static inline void mdelay(uint32_t ms)
{
	udelay(ms * 1000);
}

#endif
