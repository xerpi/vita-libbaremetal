/* SPDX-License-Identifier: MIT */
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>
#include "iftu.h"
#include "hdmi.h"
#include "lcd.h"
#include "oled.h"

/* Brightness scale of display_set_brightness(), 0 turns the panel off */
#define DISPLAY_BRIGHTNESS_MAX 0x10000

enum display_type {
	DISPLAY_TYPE_OLED,
	DISPLAY_TYPE_LCD,
	DISPLAY_TYPE_HDMI,
};

struct display_config {
	uint32_t addr;	/* Framebuffer shown, 0 until one is set */
	uint32_t pitch; /* In pixels */
	uint32_t width;
	uint32_t height;
};

/* The display state, filled by display_init() and kept by the caller */
struct display {
	struct display_config config;
	enum iftu_bus bus; /* The IFTU bus that feeds the display */
	enum display_type type;
	struct oled oled; /* The panel state with DISPLAY_TYPE_OLED */
	struct lcd lcd;	  /* The panel state with DISPLAY_TYPE_LCD */
	/* The last brightness set, 0 on HDMI or without a panel */
	uint32_t brightness;
};

/*
 * Start the head and its planes, nothing is shown until a framebuffer is set.
 * Returns -1 when the panel did not come up, HDMI started without a TV, or
 * hdmi_connect() failed. The head and the planes run anyway, and
 * hdmi_hotplug_poll() connects later.
 */
[[nodiscard]] int display_init(struct display *display, enum display_type type);
/*
 * The same for HDMI in a DSI_VIC_* mode, the framebuffer then has the size of
 * the mode. display_init() starts HDMI in DSI_VIC_720P60. A VIC without a
 * mode returns -1 before anything starts.
 */
[[nodiscard]] int display_init_hdmi(struct display *display, uint32_t vic);
/*
 * Show the XBGR8888 framebuffer at paddr right away. pitch is in pixels and
 * at least the width aligned to 16, 0 picks that.
 */
void display_set_framebuffer(struct display *display, uint32_t paddr,
			     uint32_t pitch);
/*
 * Show the framebuffer at paddr from the next frame on, without tearing. It
 * takes the pitch of display_set_framebuffer(). Draw into the buffer shown
 * before only once display_wait_flip() returned.
 */
void display_flip(struct display *display, uint32_t paddr);
/* Wait until the last flip is on screen, false if that takes over 100 ms */
[[nodiscard]] bool display_wait_flip(const struct display *display);
/*
 * The brightness of the OLED or LCD panel, up to DISPLAY_BRIGHTNESS_MAX. 0
 * turns the panel off and any other value back on. -1 on HDMI, which has no
 * brightness, and when the panel does not take it.
 */
[[nodiscard]] int display_set_brightness(struct display *display,
					 uint32_t brightness);
/*
 * The RGB range sent over HDMI, limited (the default) or full. Full range
 * sends the framebuffer unscaled and tells the TV so. CEA-861 allows it only
 * for a TV whose EDID lets the range be selected.
 */
void display_set_hdmi_rgb_range(enum hdmi_quantization_range range);
const struct display_config *display_get_current_config(
	const struct display *display);

#endif
