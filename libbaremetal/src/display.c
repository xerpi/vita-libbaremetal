/* SPDX-License-Identifier: MIT */
#include "display.h"
#include "pervasive.h"
#include "dsi.h"
#include "oled.h"
#include "lcd.h"
#include "hdmi.h"
#include "libc.h"
#include "timer.h"
#include "utils.h"

/* The IFTU wants the pitch in pixels aligned to this */
#define DISPLAY_PITCH_ALIGN 16

/* A few frames at any refresh rate */
#define DISPLAY_FLIP_TIMEOUT_US 100000

/* How long a running DSI head is held in reset before it starts again */
#define DISPLAY_DSI_RESET_US 100

/* clang-format off */
static const struct iftu_csc_params display_csc_identity = {
	.post_add_0		= 0,
	.post_add_1_2		= 0,
	.post_clamp_max_0	= 0x3FF,
	.post_clamp_min_0	= 0,
	.post_clamp_max_1_2	= 0x3FF,
	.post_clamp_min_1_2	= 0,
	.ctm = {
		{0x200,     0,     0},
		{    0, 0x200,     0},
		{    0,     0, 0x200}
	}
};

/* BT.709 limited range YCbCr to RGB */
static const struct iftu_csc_params display_csc_bt709_ycbcr_to_rgb = {
	.post_add_0		= 0x40,
	.post_add_1_2		= 0x202,
	.post_clamp_max_0	= 0x3FF,
	.post_clamp_min_0	= 0,
	.post_clamp_max_1_2	= 0,
	.post_clamp_min_1_2	= 0,
	.ctm = {
		{0x254,     0, 0x395},
		{0x254, 0xF93, 0xEF0},
		{0x254, 0x439,     0}
	}
};

/* BT.709 full range YPbPr to RGB */
static const struct iftu_csc_params display_csc_bt709_ypbpr_to_rgb = {
	.post_add_0		= 0,
	.post_add_1_2		= 0x202,
	.post_clamp_max_0	= 0x3FF,
	.post_clamp_min_0	= 0,
	.post_clamp_max_1_2	= 0,
	.post_clamp_min_1_2	= 0,
	.ctm = {
		{0x200,     0, 0x326},
		{0x200, 0xFA1, 0xF11},
		{0x200, 0x3B6,     0}
	}
};

/* Full range RGB to limited range RGB (64 to 940) */
static const struct iftu_csc_params display_csc_rgb_full_to_limited = {
	.post_add_0		= 0x40,
	.post_add_1_2		= 0x40,
	.post_clamp_max_0	= 0x3AC,
	.post_clamp_min_0	= 0x40,
	.post_clamp_max_1_2	= 0x3AC,
	.post_clamp_min_1_2	= 0x40,
	.ctm = {
		{0x1B7,     0,     0},
		{    0, 0x1B7,     0},
		{    0,     0, 0x1B7}
	}
};
/* clang-format on */

/* Point a bank of a plane at the current framebuffer */
static void display_load_bank(const struct display *display,
			      enum iftu_plane plane, enum iftu_bank bank)
{
	const struct iftu_framebuf fb = {
		.paddr0 = display->config.addr,
		.pixelformat = IFTU_PIXELFORMAT_BGRX8888,
		.width = display->config.width,
		.height = display->config.height,
		.pitch = display->config.pitch,
	};

	iftu_plane_load_bank(display->bus, plane, bank, &fb, 0, 0,
			     display->config.width, display->config.height);
}

/* The colour conversion of the HDMI planes for an RGB range */
static const struct iftu_csc_params *display_hdmi_csc(
	enum hdmi_quantization_range range)
{
	return range == HDMI_QUANTIZATION_RANGE_FULL
		       ? &display_csc_identity
		       : &display_csc_rgb_full_to_limited;
}

/* Alpha and colour conversion of a plane, then both banks off */
static void display_init_iftu_plane(const struct display *display,
				    enum iftu_plane plane)
{
	const enum iftu_bus bus = display->bus;

	iftu_plane_set_alpha(bus, plane, IFTU_PLANE_ALPHA_OPAQUE);
	iftu_plane_set_csc_ycbcr(bus, plane, &display_csc_bt709_ycbcr_to_rgb);
	/* HDMI sinks expect limited range RGB, the panels take the full range */
	iftu_plane_set_csc_rgb(
		bus, plane,
		bus == IFTU_BUS_HDMI
			? display_hdmi_csc(HDMI_QUANTIZATION_RANGE_DEFAULT)
			: &display_csc_identity);
	iftu_plane_set_csc_enabled(bus, plane, true);

	/* HDMI stays black while a plane has no size, even with its banks off */
	for (int bank = IFTU_BANK_0; bank <= IFTU_BANK_1; bank++) {
		display_load_bank(display, plane, bank);
		iftu_plane_set_bank_enabled(bus, plane, bank, false);
	}
}

/* Plane A shows the framebuffer once one is set, plane B stays off */
static void display_iftu_setup(const struct display *display, bool interlaced)
{
	const enum iftu_bus bus = display->bus;

	display_init_iftu_plane(display, IFTU_PLANE_A);
	display_init_iftu_plane(display, IFTU_PLANE_B);

	iftu_plane_select_bank(bus, IFTU_PLANE_A, IFTU_BANK_0);
	iftu_bus_alpha_blending_control(bus, IFTU_BLENDING_NORMAL);
	iftu_bus_enable(bus);
	iftu_bus_set_interlaced(bus, interlaced);
}

/* Feed the pixel clock, take the DSI head out of reset and start the video */
static int display_start_dsi(enum dsi_head head, uint32_t vic,
			     uint32_t start_mode)
{
	uint32_t pixelclock;

	if (dsi_get_vic_pixel_clock(vic, 24, &pixelclock) < 0)
		return -1;

	/*
	 * A head still running, from an earlier payload for example, stalls
	 * the IFTU a few rows into its first frame when started again. Stop it
	 * and pulse its reset first.
	 */
	if (pervasive_dsi_is_running(head)) {
		dsi_stop_master(head);
		pervasive_dsi_reset_enable(head, PERVASIVE_DSI_RESET_ALL);
		udelay(DISPLAY_DSI_RESET_US);
	}

	pervasive_dsi_set_pixel_clock(head, pixelclock);
	pervasive_dsi_clock_enable(head, PERVASIVE_DSI_CLOCK_ALL);
	pervasive_dsi_reset_disable(head, PERVASIVE_DSI_RESET_ALL);

	if (dsi_start_master(head, vic) < 0)
		return -1;
	return dsi_start_display(head, vic, start_mode);
}

static int display_start_oled(struct display *display, uint32_t vic)
{
	if (display_start_dsi(DSI_HEAD_OLED_LCD, vic, 1) < 0)
		return -1;
	return oled_init(&display->oled);
}

static int display_start_lcd(struct display *display, uint32_t vic)
{
	if (display_start_dsi(DSI_HEAD_OLED_LCD, vic, 1) < 0)
		return -1;
	return lcd_init(&display->lcd);
}

static int display_start_hdmi(uint32_t vic)
{
	if (display_start_dsi(DSI_HEAD_HDMI, vic, 0) < 0 || hdmi_init() < 0)
		return -1;

	if (!hdmi_get_hpd_state())
		return -1;

	return hdmi_connect(vic);
}

/* The framebuffer size of the mode and the planes of its bus */
static int display_setup(struct display *display, enum iftu_bus bus,
			 uint32_t vic)
{
	uint32_t width, height;
	struct dsi_timing timing;

	/* Only valid once the panel is set, the LCD has its own timings */
	if (dsi_get_vic_resolution(vic, &width, &height) < 0 ||
	    dsi_get_vic_timing(vic, &timing) < 0) {
		return -1;
	}

	display->config.addr = 0;
	display->config.pitch = ALIGN(width, DISPLAY_PITCH_ALIGN);
	display->config.width = width;
	display->config.height = height;
	display->bus = bus;

	display_iftu_setup(display, timing.interlaced);

	return 0;
}

int display_init_hdmi(struct display *display, uint32_t vic)
{
	uint32_t width, height;
	int ret;

	if (dsi_get_vic_resolution(vic, &width, &height) < 0)
		return -1;

	ret = display_start_hdmi(vic);
	display->type = DISPLAY_TYPE_HDMI;
	display->brightness = 0;
	if (display_setup(display, IFTU_BUS_HDMI, vic) < 0)
		return -1;
	return ret;
}

int display_init(struct display *display, enum display_type type)
{
	uint32_t vic = DSI_VIC_OLED_60HZ;
	int ret = 0;

	display->type = type;

	switch (type) {
	case DISPLAY_TYPE_OLED:
		ret = display_start_oled(display, vic);
		display->brightness = ret == 0 ? OLED_BRIGHTNESS_INIT : 0;
		break;
	case DISPLAY_TYPE_LCD:
		vic = DSI_VIC_LCD_60HZ;
		ret = display_start_lcd(display, vic);
		display->brightness = ret == 0 ? LCD_BRIGHTNESS_INIT : 0;
		break;
	case DISPLAY_TYPE_HDMI:
		return display_init_hdmi(display, DSI_VIC_720P60);
	}

	if (display_setup(display, IFTU_BUS_OLED_LCD, vic) < 0)
		return -1;
	return ret;
}

void display_set_framebuffer(struct display *display, uint32_t paddr,
			     uint32_t pitch)
{
	const uint32_t min_pitch =
		ALIGN(display->config.width, DISPLAY_PITCH_ALIGN);

	display->config.addr = paddr;
	display->config.pitch = max(pitch, min_pitch);

	/* Both banks, so the buffer shows whichever bank is on screen */
	display_load_bank(display, IFTU_PLANE_A, IFTU_BANK_0);
	display_load_bank(display, IFTU_PLANE_A, IFTU_BANK_1);
	iftu_plane_select_bank(display->bus, IFTU_PLANE_A, IFTU_BANK_0);
}

void display_flip(struct display *display, uint32_t paddr)
{
	const enum iftu_bank shown =
		iftu_plane_get_scanout_bank(display->bus, IFTU_PLANE_A);
	/* Load the bank that is not on screen, it takes over at the next frame */
	const enum iftu_bank bank =
		shown == IFTU_BANK_0 ? IFTU_BANK_1 : IFTU_BANK_0;

	display->config.addr = paddr;
	display_load_bank(display, IFTU_PLANE_A, bank);
	iftu_plane_select_bank(display->bus, IFTU_PLANE_A, bank);
}

bool display_wait_flip(const struct display *display)
{
	const enum iftu_bank bank =
		iftu_plane_get_selected_bank(display->bus, IFTU_PLANE_A);

	/* The plane reports the bank it scans out, it switches at a frame */
	return POLL_UNTIL_US(
		iftu_plane_get_scanout_bank(display->bus, IFTU_PLANE_A) == bank,
		DISPLAY_FLIP_TIMEOUT_US);
}

int display_set_brightness(struct display *display, uint32_t brightness)
{
	int ret = -1;

	static_assert(DISPLAY_BRIGHTNESS_MAX == OLED_BRIGHTNESS_MAX);
	static_assert(DISPLAY_BRIGHTNESS_MAX == LCD_BRIGHTNESS_MAX);

	switch (display->type) {
	case DISPLAY_TYPE_OLED:
		ret = oled_set_brightness(&display->oled, brightness);
		break;
	case DISPLAY_TYPE_LCD:
		ret = lcd_set_brightness(&display->lcd, brightness);
		break;
	case DISPLAY_TYPE_HDMI:
		break;
	}

	if (ret == 0)
		display->brightness = brightness;
	return ret;
}

void display_set_hdmi_rgb_range(enum hdmi_quantization_range range)
{
	iftu_plane_set_csc_rgb(IFTU_BUS_HDMI, IFTU_PLANE_A,
			       display_hdmi_csc(range));
	iftu_plane_set_csc_rgb(IFTU_BUS_HDMI, IFTU_PLANE_B,
			       display_hdmi_csc(range));
	hdmi_set_rgb_quantization_range(range);
}

const struct display_config *display_get_current_config(
	const struct display *display)
{
	return &display->config;
}
