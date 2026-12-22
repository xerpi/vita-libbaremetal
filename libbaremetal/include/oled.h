/* SPDX-License-Identifier: MIT */
#ifndef OLED_H
#define OLED_H

#include <stdint.h>

/* Brightness scale of oled_set_brightness(), 0 turns the display off */
#define OLED_BRIGHTNESS_MAX  0x10000
/* Where oled_init() starts, the second dimmest level */
#define OLED_BRIGHTNESS_INIT 0x800

/*
 * The color space modes of oled_set_color_space_mode(), the panel starts in
 * mode 0
 */
#define OLED_COLOR_SPACE_MODE_0 0
#define OLED_COLOR_SPACE_MODE_1 1

struct oled_panel;

/* The panel state, filled by oled_init() and kept by the caller */
struct oled {
	/* From the panel DDB */
	uint16_t supplier_id;
	uint16_t revision;		/* The supplier elective data */
	const struct oled_panel *panel; /* The tables for the revision */
	bool on;			/* The display is on */
	uint8_t color_space_mode;	/* OLED_COLOR_SPACE_MODE_* */
};

/* -1 when no panel answers the DDB read, nothing is sent to it then */
[[nodiscard]] int oled_init(struct oled *oled);
[[nodiscard]] int oled_set_brightness(struct oled *oled, uint32_t brightness);
[[nodiscard]] int oled_set_color_space_mode(struct oled *oled, uint8_t mode);
/*
 * DCS get_power_mode: 1 when the panel shows a picture, 0 when it does not,
 * -1 when the read fails
 */
int oled_display_is_on(const struct oled *oled);

#endif
