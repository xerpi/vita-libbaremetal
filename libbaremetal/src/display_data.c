#include "display_data.h"

/* clang-format off */
const struct iftu_csc_params display_csc_identity = {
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
const struct iftu_csc_params display_csc_bt709_ycbcr_to_rgb = {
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
const struct iftu_csc_params display_csc_bt709_ypbpr_to_rgb = {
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
const struct iftu_csc_params display_csc_rgb_full_to_limited = {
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
