/* SPDX-License-Identifier: MIT */
#ifndef CLOCKGEN_H
#define CLOCKGEN_H

/*
 * The clock generator chip on I2C bus 0. All of its registers are described in
 * clockgen.c, the driver only uses the clock of the WLAN/BT chip.
 */

/* Clock the I2C bus of the clock generator and set it up */
void clockgen_init(void);
/*
 * Switch the reference clock of the WLAN/BT chip, after clockgen_init().
 * Only some clock generators gate it, the others keep it running and this
 * does nothing. Returns 0, or -1 on an I2C error.
 */
[[nodiscard]] int clockgen_set_wlan_bt_clock(bool enable);

#endif
