/* SPDX-License-Identifier: MIT */
#include "display.h"
#include "pervasive.h"
#include "dsi.h"
#include "oled.h"
#include "lcd.h"
#include "hdmi.h"
#include "libc.h"
#include "utils.h"

#define FB_ADDR 0x20000000

/* The IFTU wants the pitch in pixels aligned to this */
#define DISPLAY_PITCH_ALIGN 16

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

static struct display_config current_config;

static void display_init_iftu_plane(enum iftu_bus bus, enum iftu_plane plane,
				    enum iftu_bank bank,
				    const struct display_config *dispcfg)
{
	struct iftu_framebuf fb_cfg;

	iftu_plane_set_alpha(bus, plane, IFTU_PLANE_ALPHA_OPAQUE);
	iftu_plane_set_csc2(bus, plane, &display_csc_bt709_ycbcr_to_rgb);
	/* HDMI sinks expect limited range RGB, the panels take the full range */
	iftu_plane_set_csc1(bus, plane,
			    bus == IFTU_BUS_HDMI
				    ? &display_csc_rgb_full_to_limited
				    : &display_csc_identity);
	iftu_plane_set_csc_enabled(bus, plane, true);

	fb_cfg.paddr = dispcfg->addr;
	fb_cfg.pixelformat = IFTU_PIXELFORMAT_BGRX8888;
	fb_cfg.width = dispcfg->width;
	fb_cfg.height = dispcfg->height;
	fb_cfg.pitch = dispcfg->pitch;

	iftu_plane_load_bank(bus, plane, bank, &fb_cfg, 0, 0, dispcfg->width,
			     dispcfg->height);
}

static void display_iftu_setup(enum iftu_bus bus)
{
	for (int plane = IFTU_PLANE_A; plane <= IFTU_PLANE_B; plane++) {
		for (int bank = IFTU_BANK_0; bank <= IFTU_BANK_1; bank++)
			display_init_iftu_plane(bus, plane, bank,
						&current_config);
	}

	/*
	 * Enable the first plane and select its first bank.
	 */
	iftu_plane_select_bank(bus, IFTU_PLANE_A, IFTU_BANK_0);

	/*
	 * Disable the second plane.
	 */
	iftu_plane_set_bank_enabled(bus, IFTU_PLANE_B, IFTU_BANK_0, false);
	iftu_plane_set_bank_enabled(bus, IFTU_PLANE_B, IFTU_BANK_1, false);

	iftu_bus_alpha_blending_control(bus, IFTU_BLENDING_NORMAL);

	iftu_bus_enable(bus);
}

/* Feed the pixel clock, take the DSI head out of reset and start the video */
static void display_start_dsi(enum dsi_head head, uint32_t vic,
			      uint32_t start_mode)
{
	uint32_t pixelclock;

	dsi_get_vic_pixel_clock(vic, 24, &pixelclock);

	pervasive_dsi_set_pixel_clock(head, pixelclock);
	pervasive_dsi_clock_enable(head, PERVASIVE_DSI_CLOCK_ALL);
	pervasive_dsi_reset_disable(head, PERVASIVE_DSI_RESET_ALL);

	dsi_init();
	dsi_start_master(head, vic);
	dsi_start_display(head, vic, start_mode);
}

static void display_init_oled(uint32_t vic)
{
	dsi_set_panel(DSI_PANEL_OLED);
	display_start_dsi(DSI_HEAD_OLED_LCD, vic, 1);
	oled_init();
}

static void display_init_lcd(uint32_t vic)
{
	dsi_set_panel(DSI_PANEL_LCD);
	display_start_dsi(DSI_HEAD_OLED_LCD, vic, 1);
	lcd_init();
}

static void display_init_hdmi(uint32_t vic)
{
	display_start_dsi(DSI_HEAD_HDMI, vic, 0);
	hdmi_init();

	if (hdmi_get_hpd_state())
		hdmi_connect();
}

void display_init(enum display_type type)
{
	enum iftu_bus bus = IFTU_BUS_OLED_LCD;
	uint32_t vic = DSI_VIC_PANEL_60HZ;
	uint32_t width = 0, height = 0;

	switch (type) {
	case DISPLAY_TYPE_OLED:
		display_init_oled(vic);
		break;
	case DISPLAY_TYPE_LCD:
		display_init_lcd(vic);
		break;
	case DISPLAY_TYPE_HDMI:
		bus = IFTU_BUS_HDMI;
		vic = DSI_VIC_720P60;
		display_init_hdmi(vic);
		break;
	}

	/* Only valid once the panel is set, the LCD has its own timings */
	dsi_get_vic_resolution(vic, &width, &height);

	current_config.addr = FB_ADDR;
	current_config.pitch = ALIGN(width, DISPLAY_PITCH_ALIGN);
	current_config.width = width;
	current_config.height = height;

	display_iftu_setup(bus);
}

const struct display_config *display_get_current_config(void)
{
	return &current_config;
}
