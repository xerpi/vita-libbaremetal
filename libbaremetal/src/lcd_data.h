#ifndef LCD_DATA_H
#define LCD_DATA_H

#include <stdint.h>

/* Backlight controller register write */
struct lcd_bl_cmd {
	uint8_t reg;
	uint8_t data;
};

/* Ends a backlight register list */
#define LCD_BL_END 0xFF

extern const struct lcd_bl_cmd lcd_bl_reset_cmd_1[];
extern const struct lcd_bl_cmd lcd_bl_reset_cmd_2[];
extern const struct lcd_bl_cmd lcd_bl_reset_cmd_3[];
extern const struct lcd_bl_cmd lcd_bl_reset_cmd_4[];
extern const uint8_t lcd_cmd_disp_on_1[];
extern const uint8_t lcd_cmd_disp_on_2[];
extern const uint8_t lcd_cmd_disp_on_3[];
extern const uint8_t lcd_cmd_disp_off[];
extern const uint8_t lcd_cmd_colormode_0[];
extern const uint8_t lcd_cmd_colormode_1[];
extern const uint8_t lcd_cmd_unk_0[];
extern const uint8_t lcd_cmd_unk_1[];
extern const uint8_t lcd_brightness_lut[];

#endif
