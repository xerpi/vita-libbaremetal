/* SPDX-License-Identifier: MIT */
#include "draw.h"
#include "utils.h"

void draw_pixel(const struct display_config *fb, int x, int y, uint32_t color)
{
	if (x < 0 || y < 0 || (uint32_t)x >= fb->width ||
	    (uint32_t)y >= fb->height) {
		return;
	}

	*(uint32_t *)(fb->addr + 4 * (x + y * fb->pitch)) = color;
}

void draw_rectangle(const struct display_config *fb, int x, int y, int w, int h,
		    uint32_t color)
{
	/* Only the part inside the framebuffer */
	int x_end = x + w, y_end = y + h;

	x = max(x, 0);
	y = max(y, 0);
	x_end = min(x_end, (int)fb->width);
	y_end = min(y_end, (int)fb->height);

	for (int i = y; i < y_end; i++) {
		uint32_t *row = (uint32_t *)(fb->addr + 4 * i * fb->pitch);

		for (int j = x; j < x_end; j++)
			row[j] = color;
	}
}
