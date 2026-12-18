/* SPDX-License-Identifier: MIT */
#include "display.h"
#include "pervasive.h"
#include "dsi.h"
#include "oled.h"
#include "lcd.h"
#include "hdmi.h"
#include "libc.h"

#define FB_ADDR 0x20000000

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

static inline enum iftu_bus iftu_bus_for_display_type(enum display_type type)
{
	switch (type) {
	case DISPLAY_TYPE_OLED:
	case DISPLAY_TYPE_LCD:
	default:
		return IFTU_BUS_0;
	case DISPLAY_TYPE_HDMI:
		return IFTU_BUS_1;
	}
}

static void display_init_iftu_plane(enum iftu_bus bus, enum iftu_plane plane,
				    enum iftu_plane_config config,
				    const struct display_config *dispcfg)
{
	struct iftu_plane_fb_config fb_cfg;

	iftu_plane_set_alpha(bus, plane, IFTU_PLANE_ALPHA_OPAQUE);
	iftu_plane_set_csc0(bus, plane, &display_csc_bt709_ycbcr_to_rgb);
	iftu_plane_set_csc1(bus, plane, &display_csc_rgb_full_to_limited);
	iftu_plane_set_csc_enabled(bus, plane, true);

	fb_cfg.paddr = dispcfg->addr;
	fb_cfg.pixelformat = IFTU_FB_PIXELFORMAT_BGRX8888;
	fb_cfg.width = dispcfg->width;
	fb_cfg.height = dispcfg->height;
	fb_cfg.pitch = dispcfg->pitch;

	iftu_plane_config_set_config(bus, plane, config, &fb_cfg, 0, 0,
				     dispcfg->width, dispcfg->height);
}

static void display_iftu_setup(enum iftu_bus bus)
{
	display_init_iftu_plane(bus, IFTU_PLANE_A, IFTU_PLANE_CONFIG_0,
				&current_config);
	display_init_iftu_plane(bus, IFTU_PLANE_A, IFTU_PLANE_CONFIG_1,
				&current_config);
	display_init_iftu_plane(bus, IFTU_PLANE_B, IFTU_PLANE_CONFIG_0,
				&current_config);
	display_init_iftu_plane(bus, IFTU_PLANE_B, IFTU_PLANE_CONFIG_1,
				&current_config);

	/*
	 * Enable the first plane and select the first plane config.
	 */
	iftu_bus_plane_config_select(bus, IFTU_PLANE_A, IFTU_PLANE_CONFIG_0);

	/*
	 * Disable the second plane.
	 */
	iftu_plane_config_set_enabled(bus, IFTU_PLANE_B, IFTU_PLANE_CONFIG_0,
				      false);
	iftu_plane_config_set_enabled(bus, IFTU_PLANE_B, IFTU_PLANE_CONFIG_1,
				      false);

	iftu_bus_alpha_blending_control(bus, IFTU_BLENDING_NORMAL);

	iftu_bus_enable(bus);
}

static void display_init_oled(void)
{
	constexpr uint32_t vic = DSI_VIC_PANEL_60HZ;
	uint32_t pixelclock;

	dsi_set_panel(DSI_PANEL_OLED);
	dsi_get_pixelclock_for_vic(vic, 24, &pixelclock);

	pervasive_dsi_set_pixelclock(DSI_BUS_OLED_LCD, pixelclock);
	pervasive_clock_enable_dsi(DSI_BUS_OLED_LCD, PERVASIVE_DSI_CLOCK_ALL);
	pervasive_reset_exit_dsi(DSI_BUS_OLED_LCD, PERVASIVE_DSI_RESET_ALL);

	dsi_init();
	dsi_start_master(DSI_BUS_OLED_LCD, vic);
	dsi_start_display(DSI_BUS_OLED_LCD, vic, 1);

	oled_init();
}

static void display_init_lcd(void)
{
	constexpr uint32_t vic = DSI_VIC_PANEL_60HZ;
	uint32_t pixelclock;

	dsi_set_panel(DSI_PANEL_LCD);
	dsi_get_pixelclock_for_vic(vic, 24, &pixelclock);

	pervasive_dsi_set_pixelclock(DSI_BUS_OLED_LCD, pixelclock);
	pervasive_clock_enable_dsi(DSI_BUS_OLED_LCD, PERVASIVE_DSI_CLOCK_ALL);
	pervasive_reset_exit_dsi(DSI_BUS_OLED_LCD, PERVASIVE_DSI_RESET_ALL);

	dsi_init();
	dsi_start_master(DSI_BUS_OLED_LCD, vic);
	dsi_start_display(DSI_BUS_OLED_LCD, vic, 1);

	lcd_init();
}

static void display_init_hdmi(void)
{
	constexpr uint32_t vic = DSI_VIC_720P60;
	uint32_t pixelclock;

	dsi_get_pixelclock_for_vic(vic, 24, &pixelclock);

	pervasive_dsi_set_pixelclock(DSI_BUS_HDMI, pixelclock);
	pervasive_clock_enable_dsi(DSI_BUS_HDMI, PERVASIVE_DSI_CLOCK_ALL);
	pervasive_reset_exit_dsi(DSI_BUS_HDMI, PERVASIVE_DSI_RESET_ALL);

	dsi_init();
	dsi_start_master(DSI_BUS_HDMI, vic);
	dsi_start_display(DSI_BUS_HDMI, vic, 0);

	hdmi_init();

	if (hdmi_get_hpd_state())
		hdmi_connect();
}

void display_init(enum display_type type)
{
	if (type == DISPLAY_TYPE_OLED)
		display_init_oled();
	else if (type == DISPLAY_TYPE_LCD)
		display_init_lcd();
	else if (type == DISPLAY_TYPE_HDMI)
		display_init_hdmi();

	current_config.addr = FB_ADDR;

	if (type == DISPLAY_TYPE_OLED || type == DISPLAY_TYPE_LCD) {
		current_config.pitch = 960;
		current_config.width = 960;
		current_config.height = 544;
	} else {
		current_config.pitch = 1280;
		current_config.width = 1280;
		current_config.height = 720;
	}

	display_iftu_setup(iftu_bus_for_display_type(type));
}

const struct display_config *display_get_current_config(void)
{
	return &current_config;
}
