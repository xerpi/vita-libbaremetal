#include <stddef.h>
#include "dsi.h"
#include "pervasive.h"
#include "libc.h"
#include "utils.h"

#define DSI_BASE_ADDR	0xE5050000
#define DSI_REGS(i)	((void *)(DSI_BASE_ADDR + (i) * 0x10000))

#define DSI_PIXEL_SIZE	24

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

enum dsi_mode_flags {
	DSI_MODE_HFP_BLANKING	= BIT(0), /* Send the front porch as a blanking packet */
	DSI_MODE_HSW_BLANKING	= BIT(1), /* Send the sync width as a blanking packet */
	DSI_MODE_HBP_BLANKING	= BIT(2), /* Send the back porch as a blanking packet */
	DSI_MODE_NARROW		= BIT(3), /* The active width is two pixels narrower */
};

struct dsi_mode {
	uint32_t flags; /* enum dsi_mode_flags */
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

/* The OLED timing, copied from the one of the SoC revision by dsi_init() */
static struct dsi_phy_timing dsi_phy_oled;

static const struct dsi_phy_timing dsi_phy_oled_rev0  = {0x2BCF, 6, 0xF05,  1, 0x806, 0x4906, 0x16, 3, 0x20};
static const struct dsi_phy_timing dsi_phy_oled_rev1  = {0x2BCF, 6, 0x1007, 1, 0x808, 0x4906, 0x16, 3, 0x20};
static const struct dsi_phy_timing dsi_phy_720p_alt   = {0x33E0, 7, 0x150A, 2, 0x40B, 0x40CA, 8,    4, 0x20};
static const struct dsi_phy_timing dsi_phy_480p_24bpp = {0x1519, 3, 0x703,  3, 3,     0x34BD, 7,    0, 0x20};
static const struct dsi_phy_timing dsi_phy_60hz_24bpp = {0x39F5, 7, 0x1507, 5, 0x507, 0x4871, 0xB,  0, 0x20};
static const struct dsi_phy_timing dsi_phy_50hz_24bpp = {0x3A03, 7, 0x1507, 5, 0x507, 0x4884, 0xB,  0, 0x20};
static const struct dsi_phy_timing dsi_phy_480p_30bpp = {0x1A60, 3, 0xB03,  3, 3,     0x41EC, 7,    0, 0x20};
static const struct dsi_phy_timing dsi_phy_60hz_30bpp = {0x4876, 9, 0x1F09, 5, 0x709, 0x4871, 0xB,  1, 0x20};
static const struct dsi_phy_timing dsi_phy_50hz_30bpp = {0x488A, 9, 0x1F09, 5, 0x709, 0x4890, 0xB,  1, 0x20};

#define HFP	DSI_MODE_HFP_BLANKING
#define HSW	DSI_MODE_HSW_BLANKING
#define HBP	DSI_MODE_HBP_BLANKING
#define NARROW	DSI_MODE_NARROW

/*                                                  flags                   pixelclk24 phy_24bpp            pixelclk30 phy_30bpp            htotal vtotal intl hfp  hsw  hbp  vfp vsw vbp */
static const struct dsi_mode dsi_mode_oled_60hz  = {HFP | HBP,                2243100, &dsi_phy_oled,       0,       NULL,                1050,  594,   0,   20,  66,  4,   4,  4,  42}; /* 960x544 */
static const struct dsi_mode dsi_mode_oled_50hz  = {HFP | HBP,                2243100, &dsi_phy_oled,       0,       NULL,                1250,  594,   0,   20,  266, 4,   4,  4,  46}; /* 960x540 */
static const struct dsi_mode dsi_mode_oled_48hz  = {HFP | HBP,                2243100, &dsi_phy_oled,       0,       NULL,                1375,  567,   0,   20,  391, 4,   4,  4,  15}; /* 960x544 */
static const struct dsi_mode dsi_mode_720p60_alt = {HFP | HSW | HBP | NARROW, 2653427, &dsi_phy_720p_alt,   0,       NULL,                1428,  775,   0,   114, 8,   24,  4,  4,  47}; /* 1280x720, alternate timing */
static const struct dsi_mode dsi_mode_480p60     = {HFP,                      1080000, &dsi_phy_480p_24bpp, 1350000, &dsi_phy_480p_30bpp, 858,   525,   0,   16,  62,  60,  9,  6,  30}; /* 720x480 (VIC 2/3) */
static const struct dsi_mode dsi_mode_480p60_526 = {HFP,                      1080000, &dsi_phy_480p_24bpp, 1350000, &dsi_phy_480p_30bpp, 858,   526,   0,   16,  62,  60,  10, 6,  30}; /* 720x480, 526 lines */
static const struct dsi_mode dsi_mode_576p50     = {HFP,                      1080000, &dsi_phy_480p_24bpp, 1350000, &dsi_phy_480p_30bpp, 864,   625,   0,   12,  64,  68,  5,  5,  39}; /* 720x576 (VIC 17/18) */
static const struct dsi_mode dsi_mode_576p50_626 = {HFP,                      1080000, &dsi_phy_480p_24bpp, 1350000, &dsi_phy_480p_30bpp, 864,   626,   0,   12,  64,  68,  6,  5,  40}; /* 720x575, 626 lines */
static const struct dsi_mode dsi_mode_1080i60    = {0,                        2967033, &dsi_phy_60hz_24bpp, 3708791, &dsi_phy_60hz_30bpp, 2200,  1125,  1,   88,  44,  148, 2,  5,  16}; /* 1920x1080i (VIC 5) */
static const struct dsi_mode dsi_mode_1080i50    = {0,                        2970000, &dsi_phy_50hz_24bpp, 3712500, &dsi_phy_50hz_30bpp, 2640,  1125,  1,   528, 44,  148, 2,  5,  16}; /* 1920x1080i (VIC 20) */
static const struct dsi_mode dsi_mode_720p60     = {0,                        2967033, &dsi_phy_60hz_24bpp, 3708791, &dsi_phy_60hz_30bpp, 1650,  750,   0,   110, 40,  220, 5,  5,  20}; /* 1280x720 (VIC 4) */
static const struct dsi_mode dsi_mode_720p50     = {0,                        2970000, &dsi_phy_50hz_24bpp, 3712500, &dsi_phy_50hz_30bpp, 1980,  750,   0,   440, 40,  220, 5,  5,  20}; /* 1280x720 (VIC 19) */
static const struct dsi_mode dsi_mode_1080p60    = {0,                        2967033, &dsi_phy_60hz_24bpp, 3708791, &dsi_phy_60hz_30bpp, 2200,  1125,  0,   88,  44,  148, 4,  5,  36}; /* 1920x1080 (VIC 16) */
static const struct dsi_mode dsi_mode_1080p50    = {0,                        2970000, &dsi_phy_50hz_24bpp, 3712500, &dsi_phy_50hz_30bpp, 2640,  1125,  0,   528, 44,  148, 4,  5,  36}; /* 1920x1080 (VIC 31) */
static const struct dsi_mode dsi_mode_1080p24    = {0,                        2967033, &dsi_phy_60hz_24bpp, 3708791, &dsi_phy_60hz_30bpp, 2750,  1125,  0,   638, 44,  148, 4,  5,  36}; /* 1920x1080 (VIC 32) */

#undef HFP
#undef HSW
#undef HBP
#undef NARROW

static struct {
	uint32_t vic;
	const struct dsi_mode *mode;
} dsi_vic_modes[] = {
	{0,      &dsi_mode_oled_60hz},
	{0x80,   &dsi_mode_oled_50hz},
	{0x20,   &dsi_mode_oled_48hz},
	{0x8900, &dsi_mode_720p60_alt},
	{0x8300, &dsi_mode_480p60},
	{0x8370, &dsi_mode_480p60_526},
	{0x8480, &dsi_mode_576p50},
	{0x84F0, &dsi_mode_576p50_626},
	{0x8500, &dsi_mode_1080i60},
	{0x8580, &dsi_mode_1080i50},
	{0x8600, &dsi_mode_720p60},
	{0x8680, &dsi_mode_720p50},
	{0x8710, &dsi_mode_1080p60},
	{0x8790, &dsi_mode_1080p50},
	{0x8730, &dsi_mode_1080p24},
};

static int dsi_lanes_for_bus[] = {
	[DSI_BUS_0] = 2,
	[DSI_BUS_1] = 3
};

/*
 * What the head drives. Head 0: 0 for the OLED, 1 for the LCD.
 * Head 1: 1 selects the program with fixed blanking packets.
 */
static int dsi_output_for_bus[] = {
	[DSI_BUS_0] = 0,
	[DSI_BUS_1] = 2
};

static const struct dsi_mode *
dsi_get_mode_for_vic(uint32_t vic)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(dsi_vic_modes); i++) {
		if (dsi_vic_modes[i].vic == vic)
			return dsi_vic_modes[i].mode;
	}

	return NULL;
}

void dsi_init(void)
{
	if ((pervasive_get_soc_revision() & 0x1FF00) > 0xFF)
		memcpy(&dsi_phy_oled, &dsi_phy_oled_rev1, sizeof(dsi_phy_oled));
	else
		memcpy(&dsi_phy_oled, &dsi_phy_oled_rev0, sizeof(dsi_phy_oled));
}

int dsi_get_dimensions_for_vic(uint32_t vic, uint32_t *width, uint32_t *height)
{
	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);
	if (!mode)
		return -1;

	if (width) {
		*width = mode->htotal - (mode->hbp + mode->hfp) - mode->hsw;
		if (mode->flags & DSI_MODE_NARROW)
			*width -= 2;
	}

	if (height) {
		if (mode->interlaced == 1)
			*height = mode->vtotal + 1 - 2 * (mode->vfp + mode->vsw + mode->vbp);
		else
			*height = mode->vtotal - (mode->vbp + mode->vsw) - mode->vfp;
	}

	return 0;
}

int dsi_get_pixelclock_for_vic(uint32_t vic, uint32_t bpp, uint32_t *pixelclock)
{
	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);
	if (!mode)
		return -1;

	if (pixelclock) {
		if (bpp == 24)
			*pixelclock = mode->pixelclock_24bpp;
		else
			*pixelclock = mode->pixelclock_30bpp;
	}

	return 0;
}

/* Head 0: the panel video program. */
static uint32_t dsi_build_panel_program(uint32_t *program,
					const struct dsi_mode *mode,
					int output)
{
	uint32_t *p = program;
	uint32_t blank = output == 0 ? 0x400b4019 : 0x400b7819;
	uint32_t width = mode->htotal - (mode->hfp + mode->hsw);

	*p++ = 0x407ffff;
	*p++ = 0xa3000082;
	*p++ = 0x28000004;
	*p++ = 0x10000001;
	*p++ = blank;
	*p++ = ((mode->vsw + mode->vbp - 2) & 0xffff) | 0x4020000;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = blank;
	*p++ = ((mode->vtotal - 1 - mode->vsw - mode->vbp - mode->vfp) & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = ((mode->hbp * 768 - 0xa00) & 0xffffff) | 0x40000019;
	*p++ = (((width - mode->hbp) * 768) & 0xffffff) | 0x4000003e;
	*p++ = ((mode->vfp - 1) & 0xffff) | 0x4020000;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = blank;
	*p++ = 0xc000000;

	return p - program;
}

/* Head 1, output 1: a program with fixed blanking packets. */
static uint32_t dsi_build_fixed_program(uint32_t *program,
					const struct dsi_mode *mode,
					int lanes)
{
	uint32_t *p = program;
	uint32_t width = mode->htotal - (mode->hfp + mode->hsw + mode->hbp);
	uint32_t pixels;

	if (mode->flags & DSI_MODE_NARROW)
		width -= 2;

	pixels = ((width * 768) & 0xffffff) | 0x4000003e;

	*p++ = 0x40effff;
	*p++ = lanes == 3 ? 0xa30000a4 : 0xa30000a2;
	*p++ = 0x28000004;
	*p++ = 0x10000001;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = ((mode->vbp + mode->vsw - 3) & 0xffff) | 0x4010000;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = 0x40005619;
	*p++ = pixels;
	*p++ = 0x40015019;
	*p++ = ((mode->vtotal - 2 - mode->vsw - mode->vbp - mode->vfp) & 0xffff) | 0x4030000;
	*p++ = 0x10000021;
	*p++ = 0x40005619;
	*p++ = pixels;
	*p++ = 0x40015019;
	*p++ = 0x10000021;
	*p++ = ((mode->vfp - 2) & 0xffff) | 0x4010000;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = 0xc000000;

	return p - program;
}

/*
 * A horizontal blanking period: a blanking packet of the given size when the
 * mode flag asks for one, otherwise a wait for the given event.
 */
static uint32_t dsi_blank(int use_packet, uint32_t bytes, uint32_t wait, uint32_t vc)
{
	if (use_packet)
		return ((bytes & 0xffff) << 8) | 0x40000019 | vc;
	return wait;
}

/* The pixel stream packet of one line. */
static uint32_t dsi_pixels(uint32_t width, uint32_t pixel_size, uint32_t vc)
{
	if (pixel_size == 24)
		return ((width * 768) & 0xffffff) | 0x4000003e | vc;
	return ((width * 960) & 0xffff00) | 0x40000029 | vc;
}

/* Head 1: a progressive HDMI video program. */
static uint32_t dsi_build_progressive_program(uint32_t *program,
					      const struct dsi_mode *mode,
					      int lanes, uint32_t pixel_size)
{
	uint32_t *p = program;
	uint32_t flags = mode->flags;
	uint32_t width = mode->htotal - (mode->hfp + mode->hsw + mode->hbp);
	uint32_t lines = mode->vtotal - (mode->vfp + mode->vsw + mode->vbp);
	uint32_t hfp = dsi_blank(1, (mode->hfp * pixel_size >> 3) - 12, 0, 0);
	uint32_t hsw = dsi_blank(flags & DSI_MODE_HSW_BLANKING, (mode->hsw * pixel_size >> 3) - 10, 0x28000002, 0);
	uint32_t hbp = dsi_blank(flags & DSI_MODE_HBP_BLANKING, (mode->hbp * pixel_size >> 3) - 10, 0x28000010, 0);
	uint32_t pixels = dsi_pixels(width, pixel_size, 0);

	*p++ = (flags & DSI_MODE_HFP_BLANKING) ? 0x417ffff : 0x40dffff;
	*p++ = lanes == 3 ? 0xa30000a4 : 0xa30000a2;
	*p++ = 0x28000004;
	*p++ = 0x10000001;
	*p++ = hsw;
	*p++ = 0x10000031;
	*p++ = ((mode->vsw - 2) & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = hsw;
	*p++ = 0x10000031;
	*p++ = 0x28000008;
	*p++ = 0x10000011;
	*p++ = hsw;
	*p++ = 0x10000031;
	*p++ = ((mode->vbp - 2) & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = hsw;
	*p++ = 0x10000031;

	if (flags & DSI_MODE_HFP_BLANKING) {
		*p++ = 0x28000001;
		*p++ = 0x10000021;
		*p++ = hsw;
		*p++ = 0x10000031;
		*p++ = hbp;
		*p++ = pixels;
		*p++ = hfp;
		*p++ = ((lines - 2) & 0xffff) | 0x4050000;
		*p++ = 0x10000021;
		*p++ = hsw;
		*p++ = 0x10000031;
		*p++ = hbp;
		*p++ = pixels;
		*p++ = hfp;
		*p++ = 0x10000021;
		*p++ = hsw;
		*p++ = 0x10000031;
		*p++ = ((mode->vfp - 2) & 0xffff) | 0x4030000;
	} else {
		*p++ = ((lines - 1) & 0xffff) | 0x4050000;
		*p++ = 0x28000001;
		*p++ = 0x10000021;
		*p++ = hsw;
		*p++ = 0x10000031;
		*p++ = hbp;
		*p++ = pixels;
		*p++ = ((mode->vfp - 1) & 0xffff) | 0x4030000;
	}

	*p++ = 0x28000001;
	*p++ = 0x10000021;
	*p++ = hsw;
	*p++ = 0x10000031;
	*p++ = 0xc000000;

	return p - program;
}

/*
 * Head 1: an interlaced HDMI video program, both fields. The video is sent on
 * virtual channel 2, the vertical sync of the second field on channel 3.
 */
static uint32_t dsi_build_interlaced_program(uint32_t *program,
					     const struct dsi_mode *mode,
					     int lanes, uint32_t pixel_size)
{
	uint32_t *p = program;
	uint32_t flags = mode->flags;
	uint32_t width = mode->htotal - (mode->hfp + mode->hsw + mode->hbp);
	uint32_t lines = (mode->vtotal + 1 - 2 * (mode->vsw + mode->vfp + mode->vbp)) >> 1;
	uint32_t hsw = dsi_blank(flags & DSI_MODE_HSW_BLANKING, (mode->hsw * pixel_size >> 3) - 10, 0x28000002, 0x80);
	uint32_t hbp = dsi_blank(flags & DSI_MODE_HBP_BLANKING, (mode->hbp * pixel_size >> 3) - 10, 0x28000010, 0x80);
	uint32_t pixels = dsi_pixels(width, pixel_size, 0x80);
	uint32_t active = ((lines - 1) & 0xffff) | 0x4050000;

	*p++ = 0x415ffff;
	*p++ = lanes == 3 ? 0xa30000a4 : 0xa30000a2;

	/* First field */
	*p++ = 0x28800005;
	*p++ = 0x10000081;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = ((mode->vsw - 2) & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x100000a1;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = 0x28000008;
	*p++ = 0x10000091;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = ((mode->vbp - 3) & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x100000a1;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = active;
	*p++ = 0x28000001;
	*p++ = 0x100000a1;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = hbp;
	*p++ = pixels;
	*p++ = (mode->vfp & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x100000a1;
	*p++ = hsw;
	*p++ = 0x100000b1;

	/* Second field */
	*p++ = 0x28000004;
	*p++ = 0x100000c1;
	*p++ = ((mode->vsw - 1) & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x100000a1;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = 0x28000008;
	*p++ = 0x100000d1;
	*p++ = ((mode->vbp - 2) & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x100000a1;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = active;
	*p++ = 0x28000001;
	*p++ = 0x100000a1;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = hbp;
	*p++ = pixels;
	*p++ = ((mode->vfp - 1) & 0xffff) | 0x4030000;
	*p++ = 0x28000001;
	*p++ = 0x100000a1;
	*p++ = hsw;
	*p++ = 0x100000b1;
	*p++ = 0xc000000;

	return p - program;
}

void dsi_start_master(enum dsi_bus bus, uint32_t vic)
{
	static const uint32_t pixel_size = DSI_PIXEL_SIZE;

	uint32_t program[64];
	uint32_t program_length;
	const struct dsi_phy_timing *phy;
	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);
	volatile uint32_t *dsi_regs = DSI_REGS(bus);
	int lanes = dsi_lanes_for_bus[bus];
	int output = dsi_output_for_bus[bus];
	uint32_t i;

	pervasive_dsi_misc_unk_enable(bus);

	dsi_regs[0x15] = 0;
	dsi_regs[0x146] = 1;

	if ((pervasive_get_soc_revision() & 0x1FF00) > 0xFF) {
		dsi_regs[0x240] = (dsi_regs[0x240] & 0xFFFFFFFC) | 2;
		dsi_regs[0x241] = (dsi_regs[0x241] & 0xFFFFFFFC) | 2;
		dsi_regs[0x242] = (dsi_regs[0x242] & 0xFFFFFFFC) | 2;
		if (lanes == 3)
			dsi_regs[0x243] = (dsi_regs[0x243] & 0xFFFFFFFC) | 2;
	}

	dsi_regs[0x250] = 0x200;
	dsi_regs[0x251] = 0x200;
	dsi_regs[0x252] = 0x200;
	if (lanes == 3)
		dsi_regs[0x253] = 0x200;

	if (pixel_size == 24)
		phy = mode->phy_24bpp;
	else
		phy = mode->phy_30bpp;

	if (phy) {
		dsi_regs[0x204] = phy->lineinitcnt;
		dsi_regs[0x205] = phy->lptxtimecnt;
		dsi_regs[0x206] = phy->tclk_headercnt;
		dsi_regs[0x207] = phy->tclk_trailcnt;
		dsi_regs[0x208] = phy->ths_headercnt;
		dsi_regs[0x209] = phy->twakeup;
		dsi_regs[0x20A] = phy->tclk_postcnt;
		dsi_regs[0x20B] = phy->ths_trailcnt;
		dsi_regs[0x20C] = phy->hstxvregcnt;
		dsi_regs[0x20F] = phy->lptxtimecnt | (phy->lptxtimecnt << 16);
	}

	if (bus == DSI_BUS_1) {
		dsi_regs[0x20D] = 0xF;
		dsi_regs[0x20E] = 0;
		dsi_regs[0x201] = 1;
		dsi_regs[0x145] = 0xFFFFFFFF;

		if (output == 1)
			program_length = dsi_build_fixed_program(program, mode, lanes);
		else if (mode->interlaced == 0)
			program_length = dsi_build_progressive_program(program, mode,
								       lanes, pixel_size);
		else
			program_length = dsi_build_interlaced_program(program, mode,
								      lanes, pixel_size);
	} else {
		dsi_regs[0x20D] = 7;
		dsi_regs[0x20E] = 0;
		dsi_regs[0x201] = 1;
		dsi_regs[0x145] = 0xFFFFFFFF;

		program_length = dsi_build_panel_program(program, mode, output);
	}

	for (i = 0; i < program_length; i++)
		dsi_regs[0x140] = program[i];

	dsi_regs[0x147] = 1;
}

void dsi_stop_master(enum dsi_bus bus)
{
	volatile uint32_t *dsi_regs = DSI_REGS(bus);
	int lanes = dsi_lanes_for_bus[bus];

	while ((dsi_regs[0x12] & 0xF) != 0)
		;

	dsi_regs[0x145] = 0xffffffff;
	dsi_regs[0x250] = 1;
	dsi_regs[0x251] = 1;
	dsi_regs[0x252] = 1;
	if (lanes == 3)
		dsi_regs[0x253] = 1;
	dsi_regs[0x20D] = 0;
	dsi_regs[0x201] = 1;
	dsb();

	pervasive_dsi_misc_unk_disable(bus);
}

void dsi_start_display(enum dsi_bus bus, uint32_t vic, uint32_t start_mode)
{
	static const uint32_t pixel_size = DSI_PIXEL_SIZE;
	static const uint32_t intr_mask = 2;

	static const uint32_t lookup[] = {2, 2, 3, 4};

	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);
	volatile uint32_t *dsi_regs = DSI_REGS(bus);
	int lanes = dsi_lanes_for_bus[bus];

	uint32_t flags = mode->flags;
	uint32_t htotal = mode->htotal;
	uint32_t vtotal = mode->vtotal;
	uint32_t HFP = mode->hfp;
	uint32_t HBP = mode->hbp;
	uint32_t HSW = mode->hsw;
	uint32_t VFP = mode->vfp;
	uint32_t VSW = mode->vsw;
	uint32_t VBP = mode->vbp;
	uint32_t interlaced = mode->interlaced;

	uint32_t hsync_end = HBP + HSW;
	uint32_t hact = htotal - (HBP + HSW) - HFP;
	if (flags & DSI_MODE_NARROW)
		hact -= 2;

	if (interlaced == 1)
		dsi_regs[1] = 3;
	else
		dsi_regs[1] = 0;

	uint32_t clocks_per_pixel;
	if (lanes == 2) {
		clocks_per_pixel = 6;
	} else {
		if (pixel_size == 24)
			clocks_per_pixel = 4;
		else
			clocks_per_pixel = 5;
	}

	uint32_t HFP_start = hact + hsync_end;
	uint32_t HSW_clocks = HSW * clocks_per_pixel;
	uint32_t htotal_clocks = htotal * clocks_per_pixel >> 1;
	dsi_regs[2] = htotal_clocks;

	uint32_t v20;
	uint32_t v21;

	if (interlaced == 1) {
		uint32_t v36 = HFP_start * clocks_per_pixel;
		uint32_t v37 = htotal * clocks_per_pixel >> 2;

		v20 = vtotal + 1;
		v21 = (vtotal + 1) >> 1;

		dsi_regs[3] = ((vtotal << 16) & 0x1FFF0000) | (v21 & 0x1FFF);
		dsi_regs[4] = 0x10001;
		dsi_regs[5] = (((hsync_end * clocks_per_pixel) >> 1) << 16) | (((v36 >> 1) + 1) & 0xFFFF);
		dsi_regs[7] = (((VBP + VSW - 1) << 16) & 0x1FFF0000) | ((v21 - VFP) & 0x1FFF);
		dsi_regs[8] = (((VBP + VSW + ((vtotal - 1) >> 1)) << 16) & 0x1FFF0000) | ((vtotal + 1 - VFP) & 0x1FFF);
		dsi_regs[9] = ((HSW_clocks >> 1) << 16) | 1;
		dsi_regs[0xB] = 0x10001;
		dsi_regs[0xC] = ((VSW << 16) & 0x1FFF0000) | (htotal_clocks & 0xFFFF);
		dsi_regs[0xD] = ((v21 << 16) & 0x1FFF0000) | (v37 + 1);
		dsi_regs[0xE] = (((VSW + v21) << 16) & 0x1FFF0000) | v37;
	} else {
		v20 = vtotal + 1;
		v21 = (vtotal + 1) >> 1;

		dsi_regs[3] = vtotal;
		dsi_regs[4] = 0x10001;
		dsi_regs[5] = ((((HBP + HSW) * clocks_per_pixel) >> 1) << 16) | ((((HFP_start * clocks_per_pixel) >> 1) + 1) & 0xFFFF);
		dsi_regs[7] = (((VBP + VSW) << 16) & 0x1FFF0000) | ((vtotal + 1 - VFP) & 0x1FFF);
		dsi_regs[9] = ((HSW_clocks >> 1) << 16) | 1;
		dsi_regs[0xB] = 0x10001;
		dsi_regs[0xC] = ((VSW << 16) & 0x1FFF0000) | htotal_clocks;
	}

	if (lanes == 3 && pixel_size == 30) {
		uint32_t v34;
		uint32_t v35;

		if (vtotal == 525) {
			dsi_regs[5] = 0x130083A;
			dsi_regs[6] = 0x131083A;
			dsi_regs[9] = 0x9A0001;
			dsi_regs[0xA] = 0x9B0861;
			v34 = 1088;
			v35 = 4;
		} else if (vtotal == 750) {
			dsi_regs[5] = 0x28A0F0B;
			dsi_regs[6] = 0x2890F0B;
			dsi_regs[9] = 0x640001;
			dsi_regs[0xA] = 0x63101D;
			v34 = 0;
			v35 = 1092;
		} else {
			goto skip;
		}

		dsi_regs[0x1D] = v34;
		dsi_regs[0x1E] = v35;
		dsi_regs[1] |= 0x100;
	}

skip:
	dsi_regs[0xF] = 1;
	uint32_t vact_start = VBP + VSW;
	dsi_regs[0x10] = (((v21 + vact_start - 8) << 16) & 0x1FFF0000) | ((vact_start - 8) & 0x1FFF);
	if (interlaced == 1) {
		dsi_regs[0x17] = ((v21 << 16) & 0x1FFF0000) | 1;
		dsi_regs[0x18] = (((VBP + VSW + ((vtotal - 1) >> 1)) << 16) & 0x1FFF0000) | 1;
		dsi_regs[0x1B] = ((v20 << 0xE) & 0x1FFF0000) | 0x40000001;
		dsi_regs[0x19] = ((vtotal << 16) & 0x1FFF0000) | 1;
		dsi_regs[0x1A] = (((VBP + VSW - 1) << 16) & 0x1FFF0000) | 1;
		dsi_regs[0x1C] = (0xC000 * v20 & 0x1FFF0000) | 0x40000001;
	} else {
		dsi_regs[0x17] = 0x10001;
		dsi_regs[0x18] = (((VBP + VSW) << 16) & 0x1FFF0000) | 1;
		dsi_regs[0x1B] = (((VBP + VSW + (vtotal >> 1)) << 16) & 0x1FFF0000) | 0x40000001;
		dsi_regs[0x1C] = 0;
	}

	dsi_regs[0x14] = dsi_regs[0x14];
	dsi_regs[0x15] = intr_mask;
	if (bus)
		dsi_regs[0x20E] = 1;
	else
		dsi_regs[0x20E] = 0;

	uint32_t v30;
	if (start_mode == 1)
		v30 = (bus ^ 1) & 1;
	else
		v30 = 0;

	dsi_regs[0x142] = 0xFFFFFFFF;

	uint32_t v31 = (start_mode == 2) ? (bus & 1) : 0;
	if (v30 || v31 || (start_mode - 1 > 3))
		dsi_regs[0] = 1;
	else
		dsi_regs[0] = lookup[start_mode - 1];

	dmb();
}
