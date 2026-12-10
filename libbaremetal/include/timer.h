/* SPDX-License-Identifier: MIT */
#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>

/* Microseconds from a free running 1 MHz counter, wraps every 71 minutes */
uint32_t timer_get_us(void);

void udelay(uint32_t us);

static inline void mdelay(uint32_t ms)
{
	udelay(ms * 1000);
}

#endif
