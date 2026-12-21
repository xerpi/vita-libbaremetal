/* SPDX-License-Identifier: MIT */
#ifndef DRAW_H
#define DRAW_H

#include <stdint.h>
#include "display.h"

#define RGBA8(r, g, b, a)                                                    \
	((((a) & 0xFF) << 24) | (((b) & 0xFF) << 16) | (((g) & 0xFF) << 8) | \
	 (((r) & 0xFF) << 0))

#define RED    RGBA8(255, 0, 0, 255)
#define GREEN  RGBA8(0, 255, 0, 255)
#define BLUE   RGBA8(0, 0, 255, 255)
#define YELLOW RGBA8(255, 255, 0, 255)
#define CYAN   RGBA8(0, 255, 255, 255)
#define PINK   RGBA8(255, 0, 255, 255)
#define LIME   RGBA8(50, 205, 50, 255)
#define PURPLE RGBA8(147, 112, 219, 255)
#define ORANGE RGBA8(255, 128, 0, 255)
#define WHITE  RGBA8(255, 255, 255, 255)
#define BLACK  RGBA8(0, 0, 0, 255)

/*
 * The draw and font functions write into fb->addr, with its pitch, and keep
 * to its width and height. The display config is such a framebuffer.
 */
void draw_pixel(const struct display_config *fb, int x, int y, uint32_t color);
void draw_rectangle(const struct display_config *fb, int x, int y, int w, int h,
		    uint32_t color);

static inline void draw_fill_screen(const struct display_config *fb,
				    uint32_t color)
{
	draw_rectangle(fb, 0, 0, fb->width, fb->height, color);
}

#endif
