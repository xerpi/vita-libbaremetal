/* SPDX-License-Identifier: MIT */
#ifndef WM8962_H
#define WM8962_H

#include <stdint.h>
#include "utils.h"

/*
 * The audio codec of the Vita 1000. Its registers are the ones of the Wolfson WM8962, which
 * has a Linux driver. It takes 16 bit I2S at 48 kHz from I2S_PORT_7 and needs the clock of
 * I2S_PORT_3 for that.
 */

/* The outputs, a mask of them */
#define WM8962_OUTPUT_SPEAKERS	 BIT(0)
#define WM8962_OUTPUT_HEADPHONES BIT(1)

/* Volume of an output in dB. The lowest value and all below it are silent */
#define WM8962_VOLUME_MIN  (-74)
#define WM8962_VOLUME_MAX  6
#define WM8962_VOLUME_INIT (-24)

/* All return 0, or -1 when the codec does not answer */

/* Power up, takes about 150 ms. All outputs are off and at WM8962_VOLUME_INIT */
[[nodiscard]] int wm8962_init(void);
/* Power down and stop the clock of the codec */
[[nodiscard]] int wm8962_exit(void);
/* Turn on the outputs in the mask and turn off the other ones */
[[nodiscard]] int wm8962_set_outputs(uint32_t outputs);
/* The volume of the outputs in the mask */
[[nodiscard]] int wm8962_set_volume(uint32_t outputs, int volume);

#endif
