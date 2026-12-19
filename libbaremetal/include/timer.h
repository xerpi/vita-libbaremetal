/* SPDX-License-Identifier: MIT */
#ifndef TIMER_H
#define TIMER_H

#include <stdbool.h>
#include <stdint.h>

/* Microseconds from a free running 1 MHz counter, wraps every 71 minutes */
uint32_t timer_get_us(void);

void udelay(uint32_t us);

static inline void mdelay(uint32_t ms)
{
	udelay(ms * 1000);
}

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

#endif
