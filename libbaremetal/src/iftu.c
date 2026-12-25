/* SPDX-License-Identifier: MIT */
#include "iftu.h"
#include "utils.h"

#define IFTU0_BASE ((void *)0xE5020000)
#define IFTU1_BASE ((void *)0xE5030000)

/* Control registers of a bus */
#define IFTU_CREG_BASE(bus) (iftu_bases[bus] + 0x2000)

#define IFTU_CREG_CONTROL	 0x00
#define IFTU_CREG_CONTROL_ENABLE BIT(0)

#define IFTU_CREG_PLANE_CONTROL		       0x04
#define IFTU_CREG_PLANE_CONTROL_ALPHA_BLENDING BIT(0)
/* Scan out by field, for an interlaced head */
#define IFTU_CREG_PLANE_CONTROL_INTERLACED_A   BIT(2)
#define IFTU_CREG_PLANE_CONTROL_INTERLACED_B   BIT(4)

/* Selects the configuration bank of a plane */
#define IFTU_CREG_PLANE_BANK_SELECT(plane) (0x10 + (plane) * 0x08)

#define IFTU_CREG_BLENDING_CONTROL 0x20

/* Plane registers, one block per plane of each bus */
#define IFTU_PLANE_BASE(bus, plane) (iftu_bases[bus] + (plane) * 0x1000)

#define IFTU_PLANE_STATUS	       0x004
#define IFTU_PLANE_STATUS_SCANOUT_BANK BIT(1) /* Bank on screen now */

#define IFTU_PLANE_BACKGROUND(n)	 (0x080 + 4 * (n))
#define IFTU_PLANE_ALPHA_VALUE		 0x08C
#define IFTU_PLANE_ALPHA_CONTROL	 0x0A0
#define IFTU_PLANE_ALPHA_CONTROL_DISABLE BIT(0)

#define IFTU_PLANE_CSC_CONTROL	      0x100
#define IFTU_PLANE_CSC_CONTROL_ENABLE BIT(0)

/*
 * CSC for a source in YCbCr, csc_params2 in vitasdk: what is subtracted before
 * the matrix, then the matrix
 */
#define IFTU_PLANE_CSC_YCBCR_POST_ADD_0	  0x104
#define IFTU_PLANE_CSC_YCBCR_POST_ADD_1_2 0x108
#define IFTU_PLANE_CSC_YCBCR_RR		  0x10C
#define IFTU_PLANE_CSC_YCBCR_RG		  0x110
#define IFTU_PLANE_CSC_YCBCR_RB		  0x114
#define IFTU_PLANE_CSC_YCBCR_GR		  0x118
#define IFTU_PLANE_CSC_YCBCR_GG		  0x11C
#define IFTU_PLANE_CSC_YCBCR_GB		  0x120
#define IFTU_PLANE_CSC_YCBCR_BR		  0x124
#define IFTU_PLANE_CSC_YCBCR_BG		  0x128
#define IFTU_PLANE_CSC_YCBCR_BB		  0x12C

/*
 * CSC for a source in RGB, csc_params1 in vitasdk: what is added after the
 * matrix, the matrix and the clamp
 */
#define IFTU_PLANE_CSC_RGB_POST_ADD_0	      0x130
#define IFTU_PLANE_CSC_RGB_POST_ADD_1_2	      0x134
#define IFTU_PLANE_CSC_RGB_RR		      0x138
#define IFTU_PLANE_CSC_RGB_RG		      0x13C
#define IFTU_PLANE_CSC_RGB_RB		      0x140
#define IFTU_PLANE_CSC_RGB_GR		      0x144
#define IFTU_PLANE_CSC_RGB_GG		      0x148
#define IFTU_PLANE_CSC_RGB_GB		      0x14C
#define IFTU_PLANE_CSC_RGB_BR		      0x150
#define IFTU_PLANE_CSC_RGB_BG		      0x154
#define IFTU_PLANE_CSC_RGB_BB		      0x158
#define IFTU_PLANE_CSC_RGB_POST_CLAMP_MAX_0   0x15C
#define IFTU_PLANE_CSC_RGB_POST_CLAMP_MIN_0   0x160
#define IFTU_PLANE_CSC_RGB_POST_CLAMP_MAX_1_2 0x164
#define IFTU_PLANE_CSC_RGB_POST_CLAMP_MIN_1_2 0x168

/* Configuration banks of a plane */
#define IFTU_PLANE_BANK_BASE(bus, plane, bank) \
	(IFTU_PLANE_BASE(bus, plane) + 0x200 + (bank) * 0x100)

#define IFTU_PLANE_BANK_FB_PADDR0	0x00
#define IFTU_PLANE_BANK_FB_PADDR1	0x04
#define IFTU_PLANE_BANK_FB_PADDR2	0x08
/*
 * A second set of addresses, for a picture made from two (0x090 is 1): the even
 * lines come from the set above, the odd ones from this one. Only NV12 and YUV420
 * give a whole picture that way.
 */
#define IFTU_PLANE_BANK_FB_PADDR0_ODD	0x20
#define IFTU_PLANE_BANK_FB_PADDR1_ODD	0x24
#define IFTU_PLANE_BANK_FB_PADDR2_ODD	0x28
#define IFTU_PLANE_BANK_SRC_PIXELFMT	0x40
#define IFTU_PLANE_BANK_SRC_WIDTH	0x44 /* Aligned to 16 pixels */
#define IFTU_PLANE_BANK_SRC_HEIGHT	0x48 /* Aligned to 8 rows */
#define IFTU_PLANE_BANK_CONTROL		0x4C
#define IFTU_PLANE_BANK_CONTROL_DISABLE BIT(0)
#define IFTU_PLANE_BANK_SRC_ROW_PAD	0x54 /* Bytes after each row */
#define IFTU_PLANE_BANK_SRC_ROW_PAD_1_2 0x58 /* In planes 1 and 2 */
#define IFTU_PLANE_BANK_SRC_CROP_TOP	0x60
#define IFTU_PLANE_BANK_SRC_CROP_BOTTOM 0x64
#define IFTU_PLANE_BANK_SRC_CROP_LEFT	0x68
#define IFTU_PLANE_BANK_SRC_CROP_RIGHT	0x6C
#define IFTU_PLANE_BANK_DST_PIXELFMT	0xA0
#define IFTU_PLANE_BANK_DST_WIDTH	0xA4
#define IFTU_PLANE_BANK_DST_HEIGHT	0xA8
#define IFTU_PLANE_BANK_SCALE_X_INV	0xC0 /* 16.16 fixed point */
#define IFTU_PLANE_BANK_SCALE_Y_INV	0xC4 /* 16.16 fixed point */
#define IFTU_PLANE_BANK_SCALE_1_0	0x10000
#define IFTU_PLANE_BANK_DST_X		0xC8
#define IFTU_PLANE_BANK_DST_Y		0xCC
#define IFTU_PLANE_BANK_SRC_X		0xD0
#define IFTU_PLANE_BANK_SRC_Y		0xD4

static void *const iftu_bases[] = {
	[IFTU_BUS_0] = IFTU0_BASE,
	[IFTU_BUS_1] = IFTU1_BASE,
};

/* Bytes per pixel in source plane 0 */
static uint32_t iftu_bytes_per_pixel(enum iftu_pixelformat pixelformat)
{
	switch (pixelformat) {
	case IFTU_PIXELFORMAT_BGR565:
	case IFTU_PIXELFORMAT_RGB565:
	case IFTU_PIXELFORMAT_BGRA5551:
	case IFTU_PIXELFORMAT_RGBA5551:
		return 2;
	case IFTU_PIXELFORMAT_BGRX8888:
	case IFTU_PIXELFORMAT_RGBX8888:
	case IFTU_PIXELFORMAT_BGRA1010102:
	case IFTU_PIXELFORMAT_RGBA1010102:
	case IFTU_PIXELFORMAT_RGBX8888_MULT:
	case IFTU_PIXELFORMAT_BGRX8888_MULT:
	case IFTU_PIXELFORMAT_RGBA1010102_MULT:
	case IFTU_PIXELFORMAT_BGRA1010102_MULT:
		return 4;
	case IFTU_PIXELFORMAT_BGRP:
	case IFTU_PIXELFORMAT_NV12:
	case IFTU_PIXELFORMAT_YUV420:
	case IFTU_PIXELFORMAT_YUV422:
		return 1;
	default:
		return 0;
	}
}

/* Bytes that a number of pixels in a row takes in source planes 1 and 2 */
static uint32_t iftu_row_bytes_1_2(enum iftu_pixelformat pixelformat,
				   uint32_t pixels)
{
	switch (pixelformat) {
	case IFTU_PIXELFORMAT_BGRP:
	case IFTU_PIXELFORMAT_NV12:
		return pixels;
	case IFTU_PIXELFORMAT_YUV420:
	case IFTU_PIXELFORMAT_YUV422:
		return pixels / 2;
	default:
		return 0;
	}
}

/*
 * A matrix is only used between a plain RGB format and a _MULT or YCbCr one:
 * csc_rgb on the way to the latter, csc_ycbcr on the way to plain RGB.
 */
static enum iftu_pixelformat iftu_output_format(
	enum iftu_pixelformat pixelformat)
{
	switch (pixelformat) {
	case IFTU_PIXELFORMAT_NV12:
	case IFTU_PIXELFORMAT_YUV420:
	case IFTU_PIXELFORMAT_YUV422:
		return IFTU_PIXELFORMAT_BGRX8888;
	default:
		return IFTU_PIXELFORMAT_BGRX8888_MULT;
	}
}

void iftu_bus_enable(enum iftu_bus bus)
{
	void *cregs = IFTU_CREG_BASE(bus);

	write32(IFTU_CREG_CONTROL_ENABLE, cregs + IFTU_CREG_CONTROL);
	write32(IFTU_CREG_PLANE_CONTROL_ALPHA_BLENDING,
		cregs + IFTU_CREG_PLANE_CONTROL);
	dmb();
}

void iftu_bus_set_interlaced(enum iftu_bus bus, bool interlaced)
{
	constexpr uint32_t mask = IFTU_CREG_PLANE_CONTROL_INTERLACED_A |
				  IFTU_CREG_PLANE_CONTROL_INTERLACED_B;
	void *cregs = IFTU_CREG_BASE(bus);
	const uint32_t ctrl = read32(cregs + IFTU_CREG_PLANE_CONTROL) & ~mask;

	write32(interlaced ? ctrl | mask : ctrl,
		cregs + IFTU_CREG_PLANE_CONTROL);
	dmb();
}

void iftu_plane_select_bank(enum iftu_bus bus, enum iftu_plane plane,
			    enum iftu_bank bank)
{
	void *cregs = IFTU_CREG_BASE(bus);

	write32(bank, cregs + IFTU_CREG_PLANE_BANK_SELECT(plane));
	dmb();
}

enum iftu_bank iftu_plane_get_selected_bank(enum iftu_bus bus,
					    enum iftu_plane plane)
{
	const void *cregs = IFTU_CREG_BASE(bus);

	return read32(cregs + IFTU_CREG_PLANE_BANK_SELECT(plane)) ? IFTU_BANK_1
								  : IFTU_BANK_0;
}

enum iftu_bank iftu_plane_get_scanout_bank(enum iftu_bus bus,
					   enum iftu_plane plane)
{
	const void *regs = IFTU_PLANE_BASE(bus, plane);

	return (read32(regs + IFTU_PLANE_STATUS) &
		IFTU_PLANE_STATUS_SCANOUT_BANK)
		       ? IFTU_BANK_1
		       : IFTU_BANK_0;
}

void iftu_bus_alpha_blending_control(enum iftu_bus bus, uint32_t ctrl)
{
	void *cregs = IFTU_CREG_BASE(bus);

	write32(ctrl, cregs + IFTU_CREG_BLENDING_CONTROL);
	dmb();
}

void iftu_plane_set_alpha(enum iftu_bus bus, enum iftu_plane plane,
			  uint32_t alpha)
{
	void *regs = IFTU_PLANE_BASE(bus, plane);

	if (alpha == IFTU_PLANE_ALPHA_OPAQUE)
		write32(0, regs + IFTU_PLANE_ALPHA_VALUE);
	else
		write32(alpha, regs + IFTU_PLANE_ALPHA_VALUE);

	write32(alpha == IFTU_PLANE_ALPHA_OPAQUE
			? IFTU_PLANE_ALPHA_CONTROL_DISABLE
			: 0,
		regs + IFTU_PLANE_ALPHA_CONTROL);

	dmb();
}

void iftu_plane_set_background(enum iftu_bus bus, enum iftu_plane plane,
			       uint32_t c0, uint32_t c1, uint32_t c2)
{
	void *regs = IFTU_PLANE_BASE(bus, plane);

	write32(c0, regs + IFTU_PLANE_BACKGROUND(0));
	write32(c1, regs + IFTU_PLANE_BACKGROUND(1));
	write32(c2, regs + IFTU_PLANE_BACKGROUND(2));

	dmb();
}

void iftu_plane_set_csc_enabled(enum iftu_bus bus, enum iftu_plane plane,
				bool enabled)
{
	void *regs = IFTU_PLANE_BASE(bus, plane);

	write32(enabled ? IFTU_PLANE_CSC_CONTROL_ENABLE : 0,
		regs + IFTU_PLANE_CSC_CONTROL);

	dmb();
}

void iftu_plane_set_csc_ycbcr(enum iftu_bus bus, enum iftu_plane plane,
			      const struct iftu_csc_params *csc)
{
	void *regs = IFTU_PLANE_BASE(bus, plane);

	write32(csc->post_add_0, regs + IFTU_PLANE_CSC_YCBCR_POST_ADD_0);
	write32(csc->post_add_1_2, regs + IFTU_PLANE_CSC_YCBCR_POST_ADD_1_2);
	write32(csc->ctm[0][0], regs + IFTU_PLANE_CSC_YCBCR_RR);
	write32(csc->ctm[0][1], regs + IFTU_PLANE_CSC_YCBCR_RG);
	write32(csc->ctm[0][2], regs + IFTU_PLANE_CSC_YCBCR_RB);
	write32(csc->ctm[1][0], regs + IFTU_PLANE_CSC_YCBCR_GR);
	write32(csc->ctm[1][1], regs + IFTU_PLANE_CSC_YCBCR_GG);
	write32(csc->ctm[1][2], regs + IFTU_PLANE_CSC_YCBCR_GB);
	write32(csc->ctm[2][0], regs + IFTU_PLANE_CSC_YCBCR_BR);
	write32(csc->ctm[2][1], regs + IFTU_PLANE_CSC_YCBCR_BG);
	write32(csc->ctm[2][2], regs + IFTU_PLANE_CSC_YCBCR_BB);

	dmb();
}

void iftu_plane_set_csc_rgb(enum iftu_bus bus, enum iftu_plane plane,
			    const struct iftu_csc_params *csc)
{
	void *regs = IFTU_PLANE_BASE(bus, plane);

	write32(csc->post_add_0, regs + IFTU_PLANE_CSC_RGB_POST_ADD_0);
	write32(csc->post_add_1_2, regs + IFTU_PLANE_CSC_RGB_POST_ADD_1_2);
	write32(csc->ctm[0][0], regs + IFTU_PLANE_CSC_RGB_RR);
	write32(csc->ctm[0][1], regs + IFTU_PLANE_CSC_RGB_RG);
	write32(csc->ctm[0][2], regs + IFTU_PLANE_CSC_RGB_RB);
	write32(csc->ctm[1][0], regs + IFTU_PLANE_CSC_RGB_GR);
	write32(csc->ctm[1][1], regs + IFTU_PLANE_CSC_RGB_GG);
	write32(csc->ctm[1][2], regs + IFTU_PLANE_CSC_RGB_GB);
	write32(csc->ctm[2][0], regs + IFTU_PLANE_CSC_RGB_BR);
	write32(csc->ctm[2][1], regs + IFTU_PLANE_CSC_RGB_BG);
	write32(csc->ctm[2][2], regs + IFTU_PLANE_CSC_RGB_BB);
	write32(csc->post_clamp_max_0,
		regs + IFTU_PLANE_CSC_RGB_POST_CLAMP_MAX_0);
	write32(csc->post_clamp_min_0,
		regs + IFTU_PLANE_CSC_RGB_POST_CLAMP_MIN_0);
	write32(csc->post_clamp_max_1_2,
		regs + IFTU_PLANE_CSC_RGB_POST_CLAMP_MAX_1_2);
	write32(csc->post_clamp_min_1_2,
		regs + IFTU_PLANE_CSC_RGB_POST_CLAMP_MIN_1_2);

	dmb();
}

void iftu_plane_load_bank(enum iftu_bus bus, enum iftu_plane plane,
			  enum iftu_bank bank, const struct iftu_framebuf *fb,
			  uint32_t dst_x, uint32_t dst_y, uint32_t dst_w,
			  uint32_t dst_h)
{
	void *regs = IFTU_PLANE_BANK_BASE(bus, plane, bank);

	/*
	 * The source size is aligned to 16 pixels by 8 rows, the crop
	 * registers drop the alignment padding again. The row padding skips
	 * the rest of each row up to the pitch.
	 */
	const uint32_t width = ALIGN(fb->width, 16);
	const uint32_t height = ALIGN(fb->height, 8);
	const uint32_t pitch = max(fb->pitch, width);
	const uint32_t row_pad =
		(pitch - width) * iftu_bytes_per_pixel(fb->pixelformat);

	write32(fb->paddr0, regs + IFTU_PLANE_BANK_FB_PADDR0);
	write32(fb->paddr1, regs + IFTU_PLANE_BANK_FB_PADDR1);
	write32(fb->paddr2, regs + IFTU_PLANE_BANK_FB_PADDR2);
	write32(0, regs + IFTU_PLANE_BANK_FB_PADDR0_ODD);
	write32(0, regs + IFTU_PLANE_BANK_FB_PADDR1_ODD);
	write32(0, regs + IFTU_PLANE_BANK_FB_PADDR2_ODD);
	write32(fb->pixelformat, regs + IFTU_PLANE_BANK_SRC_PIXELFMT);
	write32(width, regs + IFTU_PLANE_BANK_SRC_WIDTH);
	write32(height, regs + IFTU_PLANE_BANK_SRC_HEIGHT);
	/* Writing 0 also enables the plane */
	write32(0, regs + IFTU_PLANE_BANK_CONTROL);
	write32(row_pad, regs + IFTU_PLANE_BANK_SRC_ROW_PAD);
	write32(iftu_row_bytes_1_2(fb->pixelformat, pitch - width),
		regs + IFTU_PLANE_BANK_SRC_ROW_PAD_1_2);
	write32(0, regs + IFTU_PLANE_BANK_SRC_CROP_TOP);
	write32(height - fb->height, regs + IFTU_PLANE_BANK_SRC_CROP_BOTTOM);
	write32(0, regs + IFTU_PLANE_BANK_SRC_CROP_LEFT);
	write32(width - fb->width, regs + IFTU_PLANE_BANK_SRC_CROP_RIGHT);
	write32(iftu_output_format(fb->pixelformat),
		regs + IFTU_PLANE_BANK_DST_PIXELFMT);
	write32(dst_w, regs + IFTU_PLANE_BANK_DST_WIDTH);
	write32(dst_h, regs + IFTU_PLANE_BANK_DST_HEIGHT);
	write32(IFTU_PLANE_BANK_SCALE_1_0, regs + IFTU_PLANE_BANK_SCALE_X_INV);
	write32(IFTU_PLANE_BANK_SCALE_1_0, regs + IFTU_PLANE_BANK_SCALE_Y_INV);
	write32(dst_x, regs + IFTU_PLANE_BANK_DST_X);
	write32(dst_y, regs + IFTU_PLANE_BANK_DST_Y);

	dmb();
}

void iftu_plane_set_bank_enabled(enum iftu_bus bus, enum iftu_plane plane,
				 enum iftu_bank bank, bool enabled)
{
	void *regs = IFTU_PLANE_BANK_BASE(bus, plane, bank);

	write32(enabled ? 0 : IFTU_PLANE_BANK_CONTROL_DISABLE,
		regs + IFTU_PLANE_BANK_CONTROL);

	dmb();
}
