#ifndef OLED_DATA_H
#define OLED_DATA_H

#include <stdint.h>

/*
 * Manufacturer commands of the Samsung AMS495QA01 panel, named as in Linux
 * drivers/gpu/drm/panel/panel-magnachip-d53e6ea8966.c. That driver leaves
 * 0xB0, 0xB3, 0xB4, 0xB5, 0xC6, 0xF3 and 0xF6 undocumented.
 */
#define OLED_MCS_ELVSS_ON	     0xB1
#define OLED_MCS_TEMP_SWIRE	     0xB2
#define OLED_MCS_PASSWORD_0	     0xF0
#define OLED_MCS_PASSWORD_1	     0xF1
#define OLED_MCS_ANALOG_PWR_CTL_0    0xF4
#define OLED_MCS_ANALOG_PWR_CTL_1    0xF5
#define OLED_MCS_GTCON_SET	     0xF7
#define OLED_MCS_GATELESS_SIGNAL_SET 0xF8
#define OLED_MCS_SET_GAMMA	     0xF9

/* Linux sends 0 here, the color space modes below use 0 and 1 */
#define OLED_MCS_COLOR_SPACE_MODE 0xB3

/* Sent first, then the panel specific part for the DDB revision */
extern const uint8_t oled_init_cmdlist[];
/* Panels that report revision 4 */
extern const uint8_t oled_init_rev4_cmdlist[];
/* Every other revision */
extern const uint8_t oled_init_default_cmdlist[];
/* Sent after the init lists, before the color space mode and gamma */
extern const uint8_t oled_init_late_cmdlist[];
extern const uint8_t oled_disp_on_cmdlist[];
extern const uint8_t oled_disp_off_cmdlist[];
extern const uint8_t oled_color_space_mode_0_cmdlist[];
extern const uint8_t oled_color_space_mode_1_cmdlist[];

#define OLED_BRIGHTNESS_LEVELS 16
#define OLED_GAMMA_SIZE	       22

extern const uint8_t oled_gamma[OLED_BRIGHTNESS_LEVELS][OLED_GAMMA_SIZE];
extern const uint8_t oled_elvss[OLED_BRIGHTNESS_LEVELS];

#endif
