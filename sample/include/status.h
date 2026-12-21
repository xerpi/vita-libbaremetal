/* SPDX-License-Identifier: MIT */
#ifndef STATUS_H
#define STATUS_H

#include "screen.h"

/* The date and time from the syscon clock, in UTC */
void status_draw_clock(struct screen *screen);
/* The battery charge and whether it charges, from syscon, also in the log */
void status_log_battery(void);
void status_draw_battery(struct screen *screen);

#endif
