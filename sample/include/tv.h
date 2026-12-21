/* SPDX-License-Identifier: MIT */
#ifndef TV_H
#define TV_H

#include <stdint.h>
#include <baremetal/cec.h>
#include <baremetal/display.h>
#include <baremetal/hdmi.h>
#include "screen.h"

/* The last remote keys shown */
#define TV_KEY_HISTORY 4

/* The TV on the PSTV's HDMI port and its remote, kept between frames */
struct tv_state {
	struct cec_device cec;
	struct hdmi_hotplug hotplug;
	int cec_ret;
	bool cec_on;
	bool key_held;
	uint8_t key;
	uint8_t key_history[TV_KEY_HISTORY];
	int keys;
};

/*
 * Start the HDMI output on display, and follow the TV coming and going from
 * then on
 */
void tv_init(struct tv_state *tv, struct display *display);
/*
 * Become the input the TV shows, it then sends its remote keys. Only with a
 * TV plugged in, CEC otherwise starts with the first one.
 */
void tv_start_cec(struct tv_state *tv);
/* The CEC line of the fixed info, and the labels of the remote keys */
void tv_draw_info(const struct screen *screen, const struct tv_state *tv);
/*
 * Start HDMI again when a TV comes back. It then shows another input, so
 * become the one it shows again.
 */
void tv_follow_hotplug(const struct screen *screen, struct tv_state *tv);
/* Remote keys the TV forwards over CEC, the held one and the last ones */
void tv_draw_remote(struct screen *screen, struct tv_state *tv);

#endif
