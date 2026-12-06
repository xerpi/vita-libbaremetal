#ifndef DSI_DATA_H
#define DSI_DATA_H

#include <stdint.h>
#include "utils.h"

/*
 * The D-PHY timing of a link rate, written to 0x810..0x830. These are the
 * PPI timing registers of the TC358768 (0x210..0x230).
 */
struct dsi_phy_timing {
	uint32_t lineinitcnt;
	uint32_t lptxtimecnt;
	uint32_t tclk_headercnt;
	uint32_t tclk_trailcnt;
	uint32_t ths_headercnt;
	uint32_t twakeup;
	uint32_t tclk_postcnt;
	uint32_t ths_trailcnt;
	uint32_t hstxvregcnt;
};

enum dsi_mode_flags : uint32_t {
	/* Send the front porch as a blanking packet */
	DSI_MODE_HFP_BLANKING = BIT(0),
	/* Send the sync width as a blanking packet */
	DSI_MODE_HSW_BLANKING = BIT(1),
	/* Send the back porch as a blanking packet */
	DSI_MODE_HBP_BLANKING = BIT(2),
	/* The active width is two pixels narrower */
	DSI_MODE_NARROW = BIT(3),
};

struct dsi_mode {
	enum dsi_mode_flags flags;
	uint32_t pixelclock_24bpp;
	const struct dsi_phy_timing *phy_24bpp;
	uint32_t pixelclock_30bpp;
	const struct dsi_phy_timing *phy_30bpp;
	uint32_t htotal;
	uint32_t vtotal;
	uint32_t interlaced;
	uint32_t hfp;
	uint32_t hsw;
	uint32_t hbp;
	uint32_t vfp;
	uint32_t vsw;
	uint32_t vbp;
};

struct dsi_vic_mode {
	uint32_t vic;
	const struct dsi_mode *mode;
};

#define DSI_VIC_MODE_COUNT 15

/* The OLED timing, copied from the one of the SoC revision by dsi_init() */
extern struct dsi_phy_timing dsi_phy_oled;

extern const struct dsi_phy_timing dsi_phy_oled_rev0;
extern const struct dsi_phy_timing dsi_phy_oled_rev1;

extern const struct dsi_vic_mode dsi_vic_modes[DSI_VIC_MODE_COUNT];

/* Replaces the OLED modes when the panel is an LCD */
extern const struct dsi_mode dsi_mode_lcd_60hz;

#endif
