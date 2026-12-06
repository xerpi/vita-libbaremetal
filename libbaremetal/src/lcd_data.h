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

/* Backlight setup for the boards lcd_bl_reset() tells apart */
extern const struct lcd_bl_cmd lcd_bl_reset_cmd_early[];
extern const struct lcd_bl_cmd lcd_bl_reset_cmd_mid[];
extern const struct lcd_bl_cmd lcd_bl_reset_cmd_late[];
extern const struct lcd_bl_cmd lcd_bl_reset_cmd_conexant[];
/*
 * Sleep out and panel setup for the DDB supplier elective data ranges, see
 * lcd_display_on(), then lcd_cmd_disp_on once the modes are set
 */
extern const uint8_t lcd_cmd_init_1[];
extern const uint8_t lcd_cmd_init_2[];
extern const uint8_t lcd_cmd_init_3[];
extern const uint8_t lcd_cmd_disp_on[];
extern const uint8_t lcd_cmd_disp_off[];
extern const uint8_t lcd_cmd_colormode_0[];
extern const uint8_t lcd_cmd_colormode_1[];
/* Panel mode, written through command 0xB8 */
extern const uint8_t lcd_cmd_mode_0[];
extern const uint8_t lcd_cmd_mode_1[];
extern const uint8_t lcd_brightness_lut[];

#endif
