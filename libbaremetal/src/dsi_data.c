#include "dsi_data.h"

/* clang-format off */
struct dsi_phy_timing dsi_phy_oled;

const struct dsi_phy_timing dsi_phy_oled_rev0         = {0x2BCF, 6, 0xF05,  1, 0x806, 0x4906, 0x16, 3, 0x20};
const struct dsi_phy_timing dsi_phy_oled_rev1         = {0x2BCF, 6, 0x1007, 1, 0x808, 0x4906, 0x16, 3, 0x20};
static const struct dsi_phy_timing dsi_phy_lcd        = {0x2BCF, 6, 0x1108, 1, 0x809, 0x4906, 0x65, 3, 0x20};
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

/*                                                  flags                   pixelclk24   phy_24bpp            pixelclk30   phy_30bpp            htotal vtotal intl hfp  hsw  hbp  vfp vsw vbp */
static const struct dsi_mode dsi_mode_oled_60hz  = {HFP | HBP,                2'243'100, &dsi_phy_oled,       0,         nullptr,             1050,  594,   0,   20,  66,  4,   4,  4,  42}; /* 960x544 */
static const struct dsi_mode dsi_mode_oled_50hz  = {HFP | HBP,                2'243'100, &dsi_phy_oled,       0,         nullptr,             1250,  594,   0,   20,  266, 4,   4,  4,  46}; /* 960x540 */
static const struct dsi_mode dsi_mode_oled_48hz  = {HFP | HBP,                2'243'100, &dsi_phy_oled,       0,         nullptr,             1375,  567,   0,   20,  391, 4,   4,  4,  15}; /* 960x544 */
const struct dsi_mode dsi_mode_lcd_60hz         = {HBP,                      2'356'363, &dsi_phy_lcd,        0,         nullptr,             1120,  585,   0,   136, 4,   20,  4,  4,  33}; /* 960x544 */
static const struct dsi_mode dsi_mode_720p60_alt = {HFP | HSW | HBP | NARROW, 2'653'427, &dsi_phy_720p_alt,   0,         nullptr,             1428,  775,   0,   114, 8,   24,  4,  4,  47}; /* 1280x720, alternate timing */
static const struct dsi_mode dsi_mode_480p60     = {HFP,                      1'080'000, &dsi_phy_480p_24bpp, 1'350'000, &dsi_phy_480p_30bpp, 858,   525,   0,   16,  62,  60,  9,  6,  30}; /* 720x480 (VIC 2/3) */
static const struct dsi_mode dsi_mode_480p60_526 = {HFP,                      1'080'000, &dsi_phy_480p_24bpp, 1'350'000, &dsi_phy_480p_30bpp, 858,   526,   0,   16,  62,  60,  10, 6,  30}; /* 720x480, 526 lines */
static const struct dsi_mode dsi_mode_576p50     = {HFP,                      1'080'000, &dsi_phy_480p_24bpp, 1'350'000, &dsi_phy_480p_30bpp, 864,   625,   0,   12,  64,  68,  5,  5,  39}; /* 720x576 (VIC 17/18) */
static const struct dsi_mode dsi_mode_576p50_626 = {HFP,                      1'080'000, &dsi_phy_480p_24bpp, 1'350'000, &dsi_phy_480p_30bpp, 864,   626,   0,   12,  64,  68,  6,  5,  40}; /* 720x575, 626 lines */
static const struct dsi_mode dsi_mode_1080i60    = {0,                        2'967'033, &dsi_phy_60hz_24bpp, 3'708'791, &dsi_phy_60hz_30bpp, 2200,  1125,  1,   88,  44,  148, 2,  5,  16}; /* 1920x1080i (VIC 5) */
static const struct dsi_mode dsi_mode_1080i50    = {0,                        2'970'000, &dsi_phy_50hz_24bpp, 3'712'500, &dsi_phy_50hz_30bpp, 2640,  1125,  1,   528, 44,  148, 2,  5,  16}; /* 1920x1080i (VIC 20) */
static const struct dsi_mode dsi_mode_720p60     = {0,                        2'967'033, &dsi_phy_60hz_24bpp, 3'708'791, &dsi_phy_60hz_30bpp, 1650,  750,   0,   110, 40,  220, 5,  5,  20}; /* 1280x720 (VIC 4) */
static const struct dsi_mode dsi_mode_720p50     = {0,                        2'970'000, &dsi_phy_50hz_24bpp, 3'712'500, &dsi_phy_50hz_30bpp, 1980,  750,   0,   440, 40,  220, 5,  5,  20}; /* 1280x720 (VIC 19) */
static const struct dsi_mode dsi_mode_1080p60    = {0,                        2'967'033, &dsi_phy_60hz_24bpp, 3'708'791, &dsi_phy_60hz_30bpp, 2200,  1125,  0,   88,  44,  148, 4,  5,  36}; /* 1920x1080 (VIC 16) */
static const struct dsi_mode dsi_mode_1080p50    = {0,                        2'970'000, &dsi_phy_50hz_24bpp, 3'712'500, &dsi_phy_50hz_30bpp, 2640,  1125,  0,   528, 44,  148, 4,  5,  36}; /* 1920x1080 (VIC 31) */
static const struct dsi_mode dsi_mode_1080p24    = {0,                        2'967'033, &dsi_phy_60hz_24bpp, 3'708'791, &dsi_phy_60hz_30bpp, 2750,  1125,  0,   638, 44,  148, 4,  5,  36}; /* 1920x1080 (VIC 32) */

#undef HFP
#undef HSW
#undef HBP
#undef NARROW

const struct dsi_vic_mode dsi_vic_modes[] = {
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
/* clang-format on */
