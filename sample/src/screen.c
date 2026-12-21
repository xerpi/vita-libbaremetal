/* SPDX-License-Identifier: MIT */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <baremetal/font.h>
#include "screen.h"

void screen_frame(const struct screen *screen, int x, int y, int w, int h,
		  uint32_t color)
{
	draw_rectangle(&screen->fb, x - 1, y - 1, w + 2, 1, color);
	draw_rectangle(&screen->fb, x - 1, y + h, w + 2, 1, color);
	draw_rectangle(&screen->fb, x - 1, y, 1, h, color);
	draw_rectangle(&screen->fb, x + w, y, 1, h, color);
}

void screen_label_at(const struct screen *screen, int x, int y,
		     const char *label)
{
	font_draw_string(&screen->fb, x, y, LABEL_COLOR, label);
}

void screen_label(const struct screen *screen, int line, const char *label)
{
	screen_label_at(screen, TEXT_X, LINE(line), label);
}

void screen_info(const struct screen *screen, int line, const char *label,
		 const char *fmt, ...)
{
	char buf[VALUE_COLS + 1];
	va_list args;

	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);

	screen_label(screen, line, label);
	font_draw_string(&screen->fb, VALUE_X, LINE(line), WHITE, buf);
}

void screen_clear_info(const struct screen *screen, int line)
{
	draw_rectangle(&screen->fb, VALUE_X, LINE(line),
		       TEXT_W - (VALUE_X - TEXT_X), LINE(1) - LINE(0), BLACK);
}

void screen_text(struct screen *screen, int line, const char *fmt, ...)
{
	char *old = screen->text[line];
	char buf[VALUE_COLS + 1];
	int len, old_len;
	va_list args;

	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);

	len = strlen(buf);
	old_len = strlen(old);
	for (int i = 0; i < len || i < old_len; i++) {
		const char c = i < len ? buf[i] : ' ';

		if (c != (i < old_len ? old[i] : ' ')) {
			font_draw_char(&screen->fb, VALUE_X + i * 16,
				       LINE(line), WHITE, c);
		}
	}
	memcpy(old, buf, len + 1);
}

void screen_dot(const struct screen *screen, struct dot *dot, int x, int y,
		int size, bool shown, uint32_t color)
{
	if (dot->shown && (!shown || dot->x != x || dot->y != y))
		draw_rectangle(&screen->fb, dot->x, dot->y, size, size, BLACK);
	if (shown)
		draw_rectangle(&screen->fb, x, y, size, size, color);
	dot->x = x;
	dot->y = y;
	dot->shown = shown;
}
