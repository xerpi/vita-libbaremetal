/* SPDX-License-Identifier: MIT */
#ifndef LCD_H
#define LCD_H

#include <stddef.h>
#include <stdint.h>

/* Brightness scale of lcd_set_brightness(), 0 turns the display off */
#define LCD_BRIGHTNESS_MAX  0x10000
/* Where lcd_init() starts */
#define LCD_BRIGHTNESS_INIT (LCD_BRIGHTNESS_MAX / 2)

/*
 * The modes of lcd_set_color_mode() and lcd_set_panel_mode(), the panel
 * starts in mode 0 of both
 */
#define LCD_COLOR_MODE_0 0
#define LCD_COLOR_MODE_1 1
#define LCD_PANEL_MODE_0 0
#define LCD_PANEL_MODE_1 1

/* A register write to the backlight controller, as it goes on the I2C bus */
struct lcd_backlight_cmd {
	uint8_t reg;
	uint8_t data;
};

/* The registers the board wants written before the backlight goes on */
struct lcd_backlight_info {
	const struct lcd_backlight_cmd *init;
	size_t init_count;
};

/* The panel state lcd_init() fills, kept by the caller */
struct lcd {
	/* From the panel DDB, the ID is 0 when the read failed */
	uint16_t supplier_id;
	/* Picks the init list, the newest one without a DDB */
	uint16_t supplier_elective_data;
	bool on;	    /* The display is on */
	uint8_t backlight;  /* The backlight PWM duty, 0 when it is off */
	uint8_t color_mode; /* LCD_COLOR_MODE_* */
	uint8_t panel_mode; /* LCD_PANEL_MODE_* */
};

[[nodiscard]] int lcd_init(struct lcd *lcd);
[[nodiscard]] int lcd_set_brightness(struct lcd *lcd, uint32_t brightness);
/*
 * Sent at once while the display is on, an off display takes the mode when it
 * comes back on
 */
[[nodiscard]] int lcd_set_color_mode(struct lcd *lcd, uint8_t mode);
[[nodiscard]] int lcd_set_panel_mode(struct lcd *lcd, uint8_t mode);
/*
 * DCS get_power_mode: 1 when the panel shows a picture, 0 when it does not,
 * -1 when the read fails
 */
int lcd_display_is_on(const struct lcd *lcd);

#endif
