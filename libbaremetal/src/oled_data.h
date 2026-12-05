#ifndef OLED_DATA_H
#define OLED_DATA_H

#include <stdint.h>

/* Command list entries that are not commands */
#define OLED_CMD_DELAY 0x0D /* Wait size - 1 more steps */
#define OLED_CMD_END   0xFF

extern const uint8_t oled_init_cmdlist1[];
extern const uint8_t oled_init_cmdlist2[];
extern const uint8_t oled_init_cmdlist3[];
extern const uint8_t oled_disp_on_cmdlist[];
extern const uint8_t oled_disp_off_cmdlist[];
extern const uint8_t oled_color_space_mode_0_cmdlist[];
extern const uint8_t oled_color_space_mode_1_cmdlist[];
extern const uint8_t oled_brightness_cmdlist[];

#endif
