/* SPDX-License-Identifier: MIT */
#ifndef OLED_H
#define OLED_H

#include <stdint.h>

/* Brightness scale of oled_set_brightness(), 0 turns the display off */
#define OLED_BRIGHTNESS_MAX 0x10000

int oled_init(void);
int oled_set_brightness(uint32_t brightness);

#endif
