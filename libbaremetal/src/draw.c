/* SPDX-License-Identifier: MIT */
#include "draw.h"

void draw_pixel(const struct display_config *fb, int x, int y, uint32_t color)
{
	*(uint32_t *)(fb->addr + 4 * (x + y * fb->pitch)) = color;
}

void draw_rectangle(const struct display_config *fb, int x, int y, int w, int h,
		    uint32_t color)
{
	int i, j;

	for (i = y; i < y + h; i++)
		for (j = x; j < x + w; j++)
			draw_pixel(fb, j, i, color);
}
