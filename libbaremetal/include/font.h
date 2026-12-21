/* SPDX-License-Identifier: MIT */
#ifndef FONT_H
#define FONT_H

#include <stdint.h>
#include "draw.h"

void font_draw_char(const struct display_config *fb, int x, int y,
		    uint32_t color, char c);
void font_draw_string(const struct display_config *fb, int x, int y,
		      uint32_t color, const char *s);
[[gnu::format(printf, 5, 6)]] void font_draw_stringf(
	const struct display_config *fb, int x, int y, uint32_t color,
	const char *s, ...);

#endif
