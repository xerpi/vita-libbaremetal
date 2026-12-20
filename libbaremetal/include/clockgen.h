/* SPDX-License-Identifier: MIT */
#ifndef CLOCKGEN_H
#define CLOCKGEN_H

#include <stdbool.h>

/* Clock the I2C bus of the clock generator and set it up */
void clockgen_init(void);
/*
 * Switch the reference clock of the WLAN/BT chip, after clockgen_init().
 * Only some clock generators gate it, the others keep it running and this
 * does nothing. Returns 0, or -1 on an I2C error.
 */
int clockgen_set_wlan_bt_clock(bool enable);

#endif
