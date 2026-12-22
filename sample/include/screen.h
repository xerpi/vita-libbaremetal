/* SPDX-License-Identifier: MIT */
#ifndef SCREEN_H
#define SCREEN_H

#include <stdint.h>
#include <baremetal/display.h>
#include <baremetal/draw.h>

#define GREY	    RGBA8(80, 80, 80, 255)
#define LABEL_COLOR RGBA8(150, 150, 150, 255)

/*
 * The text lines: what the console is and found at the top, the live
 * readings under a rule
 */
enum screen_line {
	LINE_TITLE,
	LINE_MODEL,
	LINE_BOARD,
	LINE_PANEL,
	LINE_EMMC,
	LINE_CARDS,
	LINE_PARTS,
	LINE_WLAN,
	LINE_SENSOR, /* The motion sensor, or CEC on the PSTV */
	LINE_RULE,
	LINE_CLOCK,
	LINE_BATTERY,
	LINE_BUTTONS,
	LINE_BUTTONS_MORE,
	LINE_STICKS,
	LINE_ACCEL,
	LINE_TOUCH,
	LINE_USB,
	LINE_USB_STATS,
	LINE_USB_INPUT,
	TEXT_LINES,
	/*
	 * The PSTV has no sticks, motion sensor or touch, but remote keys.
	 * Its syscon still answers the stick read with centered values.
	 */
	LINE_REMOTE = LINE_STICKS,
	LINE_REMOTE_LAST = LINE_ACCEL,
	/* No touch either, but two USB host ports instead of a serial one */
	LINE_USB_ETHERNET = LINE_TOUCH,
	LINE_USB_PORT = LINE_USB,
};

/*
 * Screen layout, in pixels, sized for the 960x544 panel. The 136 pixel
 * touch boxes at the bottom end just above the last line.
 */
#define SCREEN_WIDTH 960
#define LINE(n)	     (4 + (n) * 19)
#define TEXT_X	     8
#define TEXT_W	     (SCREEN_WIDTH - 2 * TEXT_X)
#define TEXT_COLS    64
/* A grey label, then the value from this column */
#define LABEL_COLS   9
#define VALUE_X	     (TEXT_X + LABEL_COLS * 16)
/* As many value characters as fit before the right edge */
#define VALUE_COLS   (TEXT_W / 16 - LABEL_COLS)
/* The top of the boxes under the text */
#define BOX_Y	     LINE(TEXT_LINES + 1)

/*
 * What each live line shows. The framebuffer is uncached, so only the
 * characters that change get drawn.
 */
struct screen {
	/* The framebuffer to draw into */
	struct display_config fb;
	char text[TEXT_LINES][TEXT_COLS];
};

/* A dot drawn last frame, to erase it */
struct dot {
	int x;
	int y;
	bool shown;
};

/* A one pixel frame around a box */
void screen_frame(const struct screen *screen, int x, int y, int w, int h,
		  uint32_t color);
void screen_label_at(const struct screen *screen, int x, int y,
		     const char *label);
void screen_label(const struct screen *screen, int line, const char *label);
/* A line of the fixed info at the top, its label and its value */
[[gnu::format(printf, 4, 5)]] void screen_info(const struct screen *screen,
					       int line, const char *label,
					       const char *fmt, ...);
/* Clear the value of a line of the fixed info */
void screen_clear_info(const struct screen *screen, int line);
/* Print the value of a live line, after its label */
[[gnu::format(printf, 3, 4)]] void screen_text(struct screen *screen, int line,
					       const char *fmt, ...);
/* Move a dot: erase it where it was and draw it where it is */
void screen_dot(const struct screen *screen, struct dot *dot, int x, int y,
		int size, bool shown, uint32_t color);

#endif
