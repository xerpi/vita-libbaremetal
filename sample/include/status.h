/* SPDX-License-Identifier: MIT */
#ifndef STATUS_H
#define STATUS_H

#include "screen.h"

/* The date and time from the syscon clock, in UTC */
void status_draw_clock(struct screen *screen);

#endif
