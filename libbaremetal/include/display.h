/* SPDX-License-Identifier: MIT */
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>
#include "iftu.h"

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

/* Start the head and its planes, nothing is shown until a framebuffer is set */
void display_init(enum display_type type);
/*
 * Show the BGRX8888 framebuffer at paddr right away. pitch is in pixels and
 * at least the width aligned to 16, 0 picks that.
 */
void display_set_framebuffer(uint32_t paddr, uint32_t pitch);
const struct display_config *display_get_current_config(void);

#endif
