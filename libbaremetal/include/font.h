/* SPDX-License-Identifier: MIT */
#ifndef FONT_H
#define FONT_H

#include <stdint.h>
#include "draw.h"

void font_draw_char(int x, int y, uint32_t color, char c);
void font_draw_string(int x, int y, uint32_t color, const char *s);
[[gnu::format(printf, 4, 5)]] void font_draw_stringf(int x, int y,
						     uint32_t color,
						     const char *s, ...);

#endif
