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
 * The framebuffer the draw and font functions write to, with the pitch and
 * size of the display. 0, the default, draws into the framebuffer shown.
 */
void draw_set_framebuffer(uint32_t addr);

void draw_pixel(int x, int y, uint32_t color);
void draw_rectangle(int x, int y, int w, int h, uint32_t color);

static inline void draw_fill_screen(uint32_t color)
{
	const struct display_config *config = display_get_current_config();
	draw_rectangle(0, 0, config->width, config->height, color);
}

#endif
