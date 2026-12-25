/* SPDX-License-Identifier: MIT */
#ifndef DSI_H
#define DSI_H

#include <stdint.h>

enum dsi_head {
	DSI_HEAD_0 = 0,
	DSI_HEAD_1 = 1,
	DSI_HEAD_OLED_LCD = DSI_HEAD_0,
	DSI_HEAD_HDMI = DSI_HEAD_1,
};

/* Panel VICs on DSI_HEAD_OLED_LCD, the LCD only runs at 60 Hz */
#define DSI_VIC_OLED_60HZ 0x00
#define DSI_VIC_OLED_50HZ 0x80
#define DSI_VIC_OLED_48HZ 0x20
#define DSI_VIC_LCD_60HZ  0x01

/* HDMI VICs */
#define DSI_VIC_480P60	   0x8300 /* 720x480 */
#define DSI_VIC_480P60_526 0x8370 /* 720x480, 526 lines */
#define DSI_VIC_576P50	   0x8480 /* 720x576 */
#define DSI_VIC_576P50_626 0x84F0 /* 720x575, 626 lines */
#define DSI_VIC_1080I60	   0x8500
#define DSI_VIC_1080I50	   0x8580
#define DSI_VIC_720P60	   0x8600
#define DSI_VIC_720P50	   0x8680
#define DSI_VIC_1080P30	   0x8710
#define DSI_VIC_1080P24	   0x8730
#define DSI_VIC_1080P25	   0x8790
/*
 * A 1280x720 panel timing for the head 1 program with fixed blanking
 * packets, not a CEA mode. HDMI sinks do not show it, through either program.
 */
#define DSI_VIC_720P60_ALT 0x8900

/* The timing of a VIC, in pixels and lines */
struct dsi_timing {
	uint32_t htotal;
	uint32_t vtotal;
	bool interlaced;
	uint32_t hfp;
	uint32_t hsw;
	uint32_t hbp;
	uint32_t vfp;
	uint32_t vsw;
	uint32_t vbp;
};

/*
 * Where the scan of a head is. The line counts from 1 to the lines of the
 * frame, an interlaced frame counts both fields in one sequence. The clock
 * counts from 1 to the clocks of a line.
 */
struct dsi_position {
	uint32_t line;
	uint32_t clock;
	bool active;	   /* Inside the active area */
	bool second_field; /* In the second field of an interlaced frame */
};

[[nodiscard]] int dsi_get_vic_resolution(uint32_t vic, uint32_t *width,
					 uint32_t *height);
[[nodiscard]] int dsi_get_vic_pixel_clock(uint32_t vic, uint32_t bpp,
					  uint32_t *pixelclock);
[[nodiscard]] int dsi_get_vic_timing(uint32_t vic, struct dsi_timing *timing);
/* -1 for a VIC without a mode, nothing is written then */
[[nodiscard]] int dsi_start_master(enum dsi_head head, uint32_t vic);
void dsi_stop_master(enum dsi_head head);
/*
 * start_mode: 0 starts at once, 1 together with the next frame of head 0 and 2 with
 * the one of head 1. The other head has to run then. Returns -1 for a VIC without a
 * mode.
 */
[[nodiscard]] int dsi_start_display(enum dsi_head head, uint32_t vic,
				    uint32_t start_mode);
/*
 * The frame interrupt is raised in the vertical blanking, once per frame, or
 * once per field in an interlaced mode. It is latched until cleared, so it can
 * be polled with the IRQ masked.
 */
void dsi_clear_frame_interrupt(enum dsi_head head);
bool dsi_frame_interrupt_pending(enum dsi_head head);

/* Where the scan is now */
void dsi_get_position(enum dsi_head head, struct dsi_position *position);

#endif
