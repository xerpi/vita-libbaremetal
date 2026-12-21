/* SPDX-License-Identifier: MIT */
#ifndef OLED_H
#define OLED_H

#include <stdbool.h>
#include <stdint.h>

/* Brightness scale of oled_set_brightness(), 0 turns the display off */
#define OLED_BRIGHTNESS_MAX 0x10000

/* The panel state, filled by oled_init() and kept by the caller */
struct oled {
	/* From the panel DDB */
	uint16_t supplier_id;
	uint16_t revision; /* The supplier elective data */
	bool on;	   /* The display is on */
};

/* -1 when no panel answers the DDB read, nothing is sent to it then */
int oled_init(struct oled *oled);
int oled_set_brightness(struct oled *oled, uint32_t brightness);

#endif
