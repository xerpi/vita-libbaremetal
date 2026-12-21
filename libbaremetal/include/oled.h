/* SPDX-License-Identifier: MIT */
#ifndef OLED_H
#define OLED_H

#include <stdbool.h>
#include <stdint.h>

/* Brightness scale of oled_set_brightness(), 0 turns the display off */
#define OLED_BRIGHTNESS_MAX  0x10000
/* Where oled_init() starts, the second dimmest level */
#define OLED_BRIGHTNESS_INIT 0x800

struct oled_panel;

/* The panel state, filled by oled_init() and kept by the caller */
struct oled {
	/* From the panel DDB */
	uint16_t supplier_id;
	uint16_t revision;		/* The supplier elective data */
	const struct oled_panel *panel; /* The tables for the revision */
	bool on;			/* The display is on */
};

/* -1 when no panel answers the DDB read, nothing is sent to it then */
int oled_init(struct oled *oled);
int oled_set_brightness(struct oled *oled, uint32_t brightness);

#endif
