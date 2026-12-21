/* SPDX-License-Identifier: MIT */
#ifndef LCD_H
#define LCD_H

#include <stdint.h>

/* Brightness scale of lcd_set_brightness(), 0 turns the display off */
#define LCD_BRIGHTNESS_MAX  0x10000
/* Where lcd_init() starts */
#define LCD_BRIGHTNESS_INIT (LCD_BRIGHTNESS_MAX / 2)

int lcd_init(void);
int lcd_set_brightness(uint32_t brightness);

#endif
