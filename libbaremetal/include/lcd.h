/* SPDX-License-Identifier: MIT */
#ifndef LCD_H
#define LCD_H

#include <stdbool.h>
#include <stdint.h>

/* Brightness scale of lcd_set_brightness(), 0 turns the display off */
#define LCD_BRIGHTNESS_MAX  0x10000
/* Where lcd_init() starts */
#define LCD_BRIGHTNESS_INIT (LCD_BRIGHTNESS_MAX / 2)

/* The panel state lcd_init() fills, kept by the caller */
struct lcd {
	/* From the panel DDB, picks the init list */
	uint16_t supplier_elective_data;
	bool on;	   /* The display is on */
	uint8_t backlight; /* The backlight PWM duty, 0 when it is off */
};

int lcd_init(struct lcd *lcd);
int lcd_set_brightness(struct lcd *lcd, uint32_t brightness);

#endif
