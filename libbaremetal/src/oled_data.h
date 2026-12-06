#ifndef OLED_DATA_H
#define OLED_DATA_H

#include <stdint.h>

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
/* Gamma and ELVSS of the dimmest brightness level */
extern const uint8_t oled_brightness_min_cmdlist[];

#endif
