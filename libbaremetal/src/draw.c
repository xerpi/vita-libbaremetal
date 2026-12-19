/* SPDX-License-Identifier: MIT */
#include "draw.h"
#include "display.h"

static uint32_t draw_framebuffer;

void draw_set_framebuffer(uint32_t addr)
{
	draw_framebuffer = addr;
}

void draw_pixel(int x, int y, uint32_t color)
{
	const struct display_config *config = display_get_current_config();
	const uint32_t addr =
		draw_framebuffer ? draw_framebuffer : config->addr;

	*(uint32_t *)(addr + 4 * (x + y * config->pitch)) = color;
}

void draw_rectangle(int x, int y, int w, int h, uint32_t color)
{
	int i, j;

	for (i = y; i < y + h; i++)
		for (j = x; j < x + w; j++)
			draw_pixel(j, i, color);
}
