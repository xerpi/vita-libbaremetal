/* SPDX-License-Identifier: MIT */
#include "iftu.h"
#include "utils.h"

#define IFTU0_BASE ((void *)0xE5020000)
#define IFTU1_BASE ((void *)0xE5030000)
/*
 * Converts pictures from memory to memory. It has the registers of one plane,
 * uses bank 0 only and is not driven here.
 */
#define IFTU2_BASE ((void *)0xE5040000)

/* Control registers of a bus */
#define IFTU_CREG_BASE(bus) (iftu_bases[bus] + 0x2000)

#define IFTU_CREG_CONTROL	 0x00
#define IFTU_CREG_CONTROL_ENABLE BIT(0)

/* Bits 5 to 7 and 9 to 12 can be written too, they change nothing visible */
#define IFTU_CREG_PLANE_CONTROL		       0x04
#define IFTU_CREG_PLANE_CONTROL_ALPHA_BLENDING BIT(0)
/* The other bank after every frame, from the selected one on */
#define IFTU_CREG_PLANE_CONTROL_AUTO_FLIP_A    BIT(1)
/* Scan out by field, for an interlaced head */
#define IFTU_CREG_PLANE_CONTROL_INTERLACED_A   BIT(2)
#define IFTU_CREG_PLANE_CONTROL_AUTO_FLIP_B    BIT(3)
#define IFTU_CREG_PLANE_CONTROL_INTERLACED_B   BIT(4)
/* Each pixel of both planes twice, a source line fills two output lines */
#define IFTU_CREG_PLANE_CONTROL_PIXEL_REPEAT   BIT(8)

/* Selects the configuration bank of a plane, in bit 0 */
#define IFTU_CREG_PLANE_BANK_SELECT(plane) (0x10 + (plane) * 0x08)
/* Bit 0 is what STATUS_FIELD of the plane reads on a progressive head */
#define IFTU_CREG_PLANE_FIELD(plane)	   (0x14 + (plane) * 0x08)

/* The output is plane A * factor A + plane B * factor B, see IFTU_BLENDING() */
#define IFTU_CREG_BLENDING_CONTROL		 0x20
#define IFTU_CREG_BLENDING_CONTROL_FACTOR_B_MASK GENMASK(1, 0)
#define IFTU_CREG_BLENDING_CONTROL_FACTOR_A_MASK GENMASK(3, 2)

/*
 * What the whole output shows once plane A has stopped, for example with a scale step
 * below IFTU_PLANE_BANK_SCALE_MIN. Black after a reset.
 */
#define IFTU_CREG_STOP_COLOR		0x24
#define IFTU_CREG_STOP_COLOR_BLUE_MASK	GENMASK(9, 0)
#define IFTU_CREG_STOP_COLOR_GREEN_MASK GENMASK(19, 10)
#define IFTU_CREG_STOP_COLOR_RED_MASK	GENMASK(29, 20)

/* Bit 0, purpose unknown, it changes nothing visible */
#define IFTU_CREG_UNK_F0 0xF0

/*
 * Plane registers, one block per plane of each bus. The interrupts are 206 for plane A
 * and 207 for plane B of bus 1, and 255 for IFTU2.
 */
#define IFTU_PLANE_BASE(bus, plane) (iftu_bases[bus] + (plane) * 0x1000)

/* IFTU2 only, a write starts a conversion */
#define IFTU_PLANE_CONTROL	     0x000
#define IFTU_PLANE_CONTROL_START     BIT(0)
#define IFTU_PLANE_CONTROL_ONE_FIELD BIT(2) /* Every second line only */
#define IFTU_PLANE_CONTROL_FIELD_ODD BIT(3) /* The odd lines, not the even */

#define IFTU_PLANE_STATUS	       0x004  /* Read only */
#define IFTU_PLANE_STATUS_FETCH_ACTIVE BIT(0) /* Ends at or before bit 8 */
#define IFTU_PLANE_STATUS_SCANOUT_BANK BIT(1) /* Bank on screen now */
#define IFTU_PLANE_STATUS_INTERLACED   BIT(2)
#define IFTU_PLANE_STATUS_FIELD	       BIT(3)
/* From the first fetch until the output took the last pixel */
#define IFTU_PLANE_STATUS_FRAME_ACTIVE BIT(8)

/* How far the frame is, read only and only on a display plane */
#define IFTU_PLANE_FETCH_POSITION	   0x008
#define IFTU_PLANE_FETCH_POSITION_ROW_MASK GENMASK(31, 16) /* Steps of 8 */
#define IFTU_PLANE_FETCHED_BYTES	   0x010 /* Of colour plane 0 */
#define IFTU_PLANE_OUTPUT_BYTES		   0x030 /* 4 for each output pixel */

/* Write 0 to clear. The ERROR bits are allowed by ERROR_INT_ENABLE */
#define IFTU_PLANE_INT_STATUS	       0x040
#define IFTU_PLANE_INT_STATUS_DONE     BIT(0) /* Frame or conversion */
/* It waits, see BANK_SRC_STEPS and BANK_DST_STEPS. They need no enable bit */
#define IFTU_PLANE_INT_STATUS_SRC_STEP BIT(1)
#define IFTU_PLANE_INT_STATUS_DST_STEP BIT(2)
#define IFTU_PLANE_INT_STATUS_ERROR_0  BIT(8) /* With bit 11, a plane stopped */
#define IFTU_PLANE_INT_STATUS_ERROR_CONFIG BIT(9)  /* Not possible settings */
#define IFTU_PLANE_INT_STATUS_ERROR_LATE   BIT(10) /* Pixels came too late */
#define IFTU_PLANE_INT_STATUS_ERROR_3	   BIT(11)

/* Bit 1 can be written too, no effect known */
#define IFTU_PLANE_INT_ENABLE		 0x050
#define IFTU_PLANE_INT_ENABLE_DONE	 BIT(0)
/* Bit n is for bit 8 + n of INT_STATUS. Plane B and IFTU2 only have 0 and 1 */
#define IFTU_PLANE_ERROR_INT_ENABLE	 0x054
#define IFTU_PLANE_ERROR_INT_ENABLE_MASK GENMASK(3, 0)

#define IFTU_PLANE_MEMORY	     0x058
/* Reads on their way at a time, 1 to 8. All other values are 8 */
#define IFTU_PLANE_MEMORY_READS_MASK GENMASK(3, 0)
/* Words of 8 bytes in a burst, 1, 4, 8 or 16. All other values are 16 */
#define IFTU_PLANE_MEMORY_BURST_MASK GENMASK(8, 4)
#define IFTU_PLANE_MEMORY_DEFAULT    0x108 /* After a reset */

/* The first register access that was refused */
#define IFTU_PLANE_REFUSED_ADDRESS 0x070
#define IFTU_PLANE_REFUSED_KIND	   0x074 /* A write clears the reason */
#define IFTU_PLANE_REFUSED_KIND_REASON_MASK   GENMASK(2, 0)
#define IFTU_PLANE_REFUSED_REASON_NONE	      0
#define IFTU_PLANE_REFUSED_REASON_NO_REGISTER 1
#define IFTU_PLANE_REFUSED_REASON_NOT_ALLOWED 4
#define IFTU_PLANE_REFUSED_KIND_ACCESS_MASK   GENMASK(9, 8)
#define IFTU_PLANE_REFUSED_ACCESS_WRITE	      1
#define IFTU_PLANE_REFUSED_ACCESS_READ	      2

#define IFTU_PLANE_BACKGROUND(n)       (0x080 + 4 * (n)) /* Component n */
#define IFTU_PLANE_BACKGROUND_MASK     GENMASK(9, 0)
/* IFTU2 writes it in the alpha of the destination */
#define IFTU_PLANE_ALPHA_VALUE	       0x08C
#define IFTU_PLANE_ALPHA_VALUE_MASK    GENMASK(7, 0)
/*
 * Make one picture from two: the even lines come from FB_PADDR, the odd ones
 * from FB_PADDR_ODD. A display plane also needs BANK_SRC_STEPS_ONE_BUFFER.
 */
#define IFTU_PLANE_TWO_PICTURES	       0x090
#define IFTU_PLANE_TWO_PICTURES_ENABLE BIT(0)
/* Plane B only: the alpha of each pixel instead of ALPHA_VALUE */
#define IFTU_PLANE_ALPHA_CONTROL       0x0A0
#define IFTU_PLANE_ALPHA_CONTROL_PIXEL BIT(0)

#define IFTU_PLANE_CHROMA_POSITION 0x100 /* enum iftu_chroma_position, bit 0 */

/* Fields of the CSC registers. A coefficient is S3.9 with 12 bits, 0x200 is 1 */
#define IFTU_PLANE_CSC_OFFSET_MASK GENMASK(9, 0)
#define IFTU_PLANE_CSC_CTM_MASK	   GENMASK(11, 0)
#define IFTU_PLANE_CSC_CLAMP_MASK  GENMASK(9, 0)

/*
 * CSC for a source in YCbCr, csc_params2 in vitasdk: what is subtracted before
 * the matrix, then the matrix
 */
#define IFTU_PLANE_CSC_YCBCR_OFFSET_0	0x104
#define IFTU_PLANE_CSC_YCBCR_OFFSET_1_2 0x108
#define IFTU_PLANE_CSC_YCBCR_CTM_00	0x10C
#define IFTU_PLANE_CSC_YCBCR_CTM_01	0x110
#define IFTU_PLANE_CSC_YCBCR_CTM_02	0x114
#define IFTU_PLANE_CSC_YCBCR_CTM_10	0x118
#define IFTU_PLANE_CSC_YCBCR_CTM_11	0x11C
#define IFTU_PLANE_CSC_YCBCR_CTM_12	0x120
#define IFTU_PLANE_CSC_YCBCR_CTM_20	0x124
#define IFTU_PLANE_CSC_YCBCR_CTM_21	0x128
#define IFTU_PLANE_CSC_YCBCR_CTM_22	0x12C

/*
 * CSC for a source in RGB, csc_params1 in vitasdk: what is added after the
 * matrix, the matrix and the clamp
 */
#define IFTU_PLANE_CSC_RGB_OFFSET_0	 0x130
#define IFTU_PLANE_CSC_RGB_OFFSET_1_2	 0x134
#define IFTU_PLANE_CSC_RGB_CTM_00	 0x138
#define IFTU_PLANE_CSC_RGB_CTM_01	 0x13C
#define IFTU_PLANE_CSC_RGB_CTM_02	 0x140
#define IFTU_PLANE_CSC_RGB_CTM_10	 0x144
#define IFTU_PLANE_CSC_RGB_CTM_11	 0x148
#define IFTU_PLANE_CSC_RGB_CTM_12	 0x14C
#define IFTU_PLANE_CSC_RGB_CTM_20	 0x150
#define IFTU_PLANE_CSC_RGB_CTM_21	 0x154
#define IFTU_PLANE_CSC_RGB_CTM_22	 0x158
#define IFTU_PLANE_CSC_RGB_CLAMP_MAX_0	 0x15C
#define IFTU_PLANE_CSC_RGB_CLAMP_MIN_0	 0x160
#define IFTU_PLANE_CSC_RGB_CLAMP_MAX_1_2 0x164
#define IFTU_PLANE_CSC_RGB_CLAMP_MIN_1_2 0x168

#define IFTU_PLANE_FILTER	   0x180
/* Else nearest. Cb and Cr with fewer samples are always bilinear */
#define IFTU_PLANE_FILTER_BILINEAR BIT(0)

/* Bits 7 to 0 of all three can be written, only two have a known effect */
#define IFTU_PLANE_OPTIONS_0		  0x3F4
#define IFTU_PLANE_OPTIONS_1		  0x3F8
/* SRC_X and SRC_Y have 8 bits instead of 10 */
#define IFTU_PLANE_OPTIONS_1_SHORT_START  BIT(1)
#define IFTU_PLANE_OPTIONS_2		  0x3FC /* IFTU2 only */
/* The smallest scale step is 0x4000 as on a display plane, not 0x2000 */
#define IFTU_PLANE_OPTIONS_2_LESS_ENLARGE BIT(0)

/* Configuration banks of a plane */
#define IFTU_PLANE_BANK_BASE(bus, plane, bank) \
	(IFTU_PLANE_BASE(bus, plane) + 0x200 + (bank) * 0x100)

/* Source, one address per colour plane, bits 3 to 0 are always 0 */
#define IFTU_PLANE_BANK_FB_PADDR0     0x00
#define IFTU_PLANE_BANK_FB_PADDR1     0x04
#define IFTU_PLANE_BANK_FB_PADDR2     0x08
/*
 * A second set of addresses, for a picture made from two (TWO_PICTURES): the
 * even lines come from the set above, the odd ones from this one. Only NV12 and
 * YUV420 give a whole picture that way.
 */
#define IFTU_PLANE_BANK_FB_PADDR0_ODD 0x20
#define IFTU_PLANE_BANK_FB_PADDR1_ODD 0x24
#define IFTU_PLANE_BANK_FB_PADDR2_ODD 0x28

/* One enum iftu_pixelformat, with or without REVERSE_BYTES and BLOCKS */
#define IFTU_PLANE_BANK_SRC_PIXELFMT 0x40
#define IFTU_PLANE_BANK_PIXELFMT_MASK \
	(BIT(31) | GENMASK(21, 12) | GENMASK(8, 0))
/* The 8 bytes of each 64 bit word in reverse order, only for a source */
#define IFTU_PLANE_BANK_PIXELFMT_REVERSE_BYTES BIT(20)
/* Blocks of 32 bytes by 8 lines one after the other, 16 by 16 for YUV420 */
#define IFTU_PLANE_BANK_PIXELFMT_BLOCKS	       BIT(31)
/*
 * YUV420 pictures of the video decoder, read through the window of
 * Pervasive2 0xF60 to 0xF70: with the chroma between the luma, or on its own
 */
#define IFTU_PLANE_BANK_PIXELFMT_DECODER_MIXED 0x80140000
#define IFTU_PLANE_BANK_PIXELFMT_DECODER_SPLIT 0x80180000

#define IFTU_PLANE_BANK_SRC_WIDTH	     0x44
#define IFTU_PLANE_BANK_WIDTH_MASK	     GENMASK(10, 4) /* In 16 pixels */
#define IFTU_PLANE_BANK_SRC_HEIGHT	     0x48
#define IFTU_PLANE_BANK_HEIGHT_MASK	     GENMASK(10, 3) /* In 8 rows */
#define IFTU_PLANE_BANK_CONTROL		     0x4C
#define IFTU_PLANE_BANK_CONTROL_DISABLE	     BIT(0)
/*
 * For a source that is written piece by piece, on display planes and IFTU2. ENABLE:
 * before each 16 source lines it waits with INT_STATUS_SRC_STEP until the status is
 * cleared. A display plane stops when that comes too late. ONE_BUFFER: with ENABLE,
 * all of them are read from the start of the source.
 */
#define IFTU_PLANE_BANK_SRC_STEPS	     0x50
#define IFTU_PLANE_BANK_SRC_STEPS_ENABLE     BIT(0)
#define IFTU_PLANE_BANK_SRC_STEPS_ONE_BUFFER BIT(1)
/* Bytes after each row */
#define IFTU_PLANE_BANK_SRC_ROW_PAD	     0x54
#define IFTU_PLANE_BANK_ROW_PAD_MASK	     GENMASK(12, 4) /* In 16 bytes */
#define IFTU_PLANE_BANK_SRC_ROW_PAD_1_2	     0x58 /* In colour planes 1 and 2 */
#define IFTU_PLANE_BANK_ROW_PAD_1_2_MASK     GENMASK(12, 3) /* In 8 bytes */
/* These get the background colour, 0 to 15 pixels or rows */
#define IFTU_PLANE_BANK_SRC_CROP_TOP	     0x60
#define IFTU_PLANE_BANK_SRC_CROP_BOTTOM	     0x64
#define IFTU_PLANE_BANK_SRC_CROP_LEFT	     0x68
#define IFTU_PLANE_BANK_SRC_CROP_RIGHT	     0x6C
#define IFTU_PLANE_BANK_CROP_MASK	     GENMASK(3, 0)

/* Destination of IFTU2, one address per colour plane as for the source */
#define IFTU_PLANE_BANK_DST_PADDR0	     0x80
#define IFTU_PLANE_BANK_DST_PADDR1	     0x84
#define IFTU_PLANE_BANK_DST_PADDR2	     0x88
/* Same fields as SRC_PIXELFMT, SRC_WIDTH and SRC_HEIGHT */
#define IFTU_PLANE_BANK_DST_PIXELFMT	     0xA0
#define IFTU_PLANE_BANK_DST_WIDTH	     0xA4
#define IFTU_PLANE_BANK_DST_HEIGHT	     0xA8
/*
 * The same for the destination of IFTU2: with ENABLE it waits with
 * INT_STATUS_DST_STEP before it writes the next 16 lines, with ONE_BUFFER the
 * destination only needs room for these.
 */
#define IFTU_PLANE_BANK_DST_STEPS	     0xB0
#define IFTU_PLANE_BANK_DST_STEPS_ENABLE     BIT(0)
#define IFTU_PLANE_BANK_DST_STEPS_ONE_BUFFER BIT(1)
/* IFTU2 only, same fields as SRC_ROW_PAD and SRC_ROW_PAD_1_2 */
#define IFTU_PLANE_BANK_DST_ROW_PAD	     0xB4
#define IFTU_PLANE_BANK_DST_ROW_PAD_1_2	     0xB8

/* Source / destination size, 16.16 fixed point, up to 0x7FFFF */
#define IFTU_PLANE_BANK_SCALE_X_INV	  0xC0
#define IFTU_PLANE_BANK_SCALE_Y_INV	  0xC4
#define IFTU_PLANE_BANK_SCALE_MASK	  GENMASK(18, 0)
#define IFTU_PLANE_BANK_SCALE_1_0	  0x10000
#define IFTU_PLANE_BANK_SCALE_MIN	  0x4000 /* A smaller one stops it */
#define IFTU2_SCALE_MIN			  0x2000
/* Where the picture starts in the output */
#define IFTU_PLANE_BANK_DST_X		  0xC8
#define IFTU_PLANE_BANK_DST_Y		  0xCC
#define IFTU_PLANE_BANK_DST_POSITION_MASK GENMASK(10, 0)
/* Where it starts in the source, in 1/256 pixels */
#define IFTU_PLANE_BANK_SRC_X		  0xD0
#define IFTU_PLANE_BANK_SRC_Y		  0xD4
#define IFTU_PLANE_BANK_SRC_POSITION_MASK GENMASK(9, 0)

static void *const iftu_bases[] = {
	[IFTU_BUS_0] = IFTU0_BASE,
	[IFTU_BUS_1] = IFTU1_BASE,
};

/* Bytes per pixel in colour plane 0 of the source */
static uint32_t iftu_bytes_per_pixel(enum iftu_pixelformat pixelformat)
{
	switch (pixelformat) {
	case IFTU_PIXELFORMAT_BGR565:
	case IFTU_PIXELFORMAT_RGB565:
	case IFTU_PIXELFORMAT_ABGR1555:
	case IFTU_PIXELFORMAT_ARGB1555:
		return 2;
	case IFTU_PIXELFORMAT_XBGR8888:
	case IFTU_PIXELFORMAT_XRGB8888:
	case IFTU_PIXELFORMAT_ABGR2101010:
	case IFTU_PIXELFORMAT_ARGB2101010:
	case IFTU_PIXELFORMAT_XYUV8888:
	case IFTU_PIXELFORMAT_XVUY8888:
	case IFTU_PIXELFORMAT_AYUV2101010:
	case IFTU_PIXELFORMAT_AVUY2101010:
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

/* Bytes that some pixels in a row take in colour planes 1 and 2 of the source */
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
 * A matrix is only used between an RGB and a YCbCr format: csc_rgb on the way to
 * YCbCr, csc_ycbcr on the way to RGB. So RGB goes out as YCbCr, and the YCbCr formats
 * with less chroma go out as RGB. The ones with 32 bits a pixel stay as they are.
 */
static enum iftu_pixelformat iftu_output_format(
	enum iftu_pixelformat pixelformat)
{
	switch (pixelformat) {
	case IFTU_PIXELFORMAT_NV12:
	case IFTU_PIXELFORMAT_YUV420:
	case IFTU_PIXELFORMAT_YUV422:
		return IFTU_PIXELFORMAT_XBGR8888;
	default:
		return IFTU_PIXELFORMAT_XVUY8888;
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

	if (alpha == IFTU_PLANE_ALPHA_PIXEL)
		write32(0, regs + IFTU_PLANE_ALPHA_VALUE);
	else
		write32(alpha, regs + IFTU_PLANE_ALPHA_VALUE);

	write32(alpha == IFTU_PLANE_ALPHA_PIXEL ? IFTU_PLANE_ALPHA_CONTROL_PIXEL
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

void iftu_plane_set_chroma_position(enum iftu_bus bus, enum iftu_plane plane,
				    enum iftu_chroma_position position)
{
	void *regs = IFTU_PLANE_BASE(bus, plane);

	write32(position, regs + IFTU_PLANE_CHROMA_POSITION);

	dmb();
}

void iftu_plane_set_csc_ycbcr(enum iftu_bus bus, enum iftu_plane plane,
			      const struct iftu_csc_params *csc)
{
	void *regs = IFTU_PLANE_BASE(bus, plane);

	write32(csc->offset_0, regs + IFTU_PLANE_CSC_YCBCR_OFFSET_0);
	write32(csc->offset_1_2, regs + IFTU_PLANE_CSC_YCBCR_OFFSET_1_2);
	write32(csc->ctm[0][0], regs + IFTU_PLANE_CSC_YCBCR_CTM_00);
	write32(csc->ctm[0][1], regs + IFTU_PLANE_CSC_YCBCR_CTM_01);
	write32(csc->ctm[0][2], regs + IFTU_PLANE_CSC_YCBCR_CTM_02);
	write32(csc->ctm[1][0], regs + IFTU_PLANE_CSC_YCBCR_CTM_10);
	write32(csc->ctm[1][1], regs + IFTU_PLANE_CSC_YCBCR_CTM_11);
	write32(csc->ctm[1][2], regs + IFTU_PLANE_CSC_YCBCR_CTM_12);
	write32(csc->ctm[2][0], regs + IFTU_PLANE_CSC_YCBCR_CTM_20);
	write32(csc->ctm[2][1], regs + IFTU_PLANE_CSC_YCBCR_CTM_21);
	write32(csc->ctm[2][2], regs + IFTU_PLANE_CSC_YCBCR_CTM_22);

	dmb();
}

void iftu_plane_set_csc_rgb(enum iftu_bus bus, enum iftu_plane plane,
			    const struct iftu_csc_params *csc)
{
	void *regs = IFTU_PLANE_BASE(bus, plane);

	write32(csc->offset_0, regs + IFTU_PLANE_CSC_RGB_OFFSET_0);
	write32(csc->offset_1_2, regs + IFTU_PLANE_CSC_RGB_OFFSET_1_2);
	write32(csc->ctm[0][0], regs + IFTU_PLANE_CSC_RGB_CTM_00);
	write32(csc->ctm[0][1], regs + IFTU_PLANE_CSC_RGB_CTM_01);
	write32(csc->ctm[0][2], regs + IFTU_PLANE_CSC_RGB_CTM_02);
	write32(csc->ctm[1][0], regs + IFTU_PLANE_CSC_RGB_CTM_10);
	write32(csc->ctm[1][1], regs + IFTU_PLANE_CSC_RGB_CTM_11);
	write32(csc->ctm[1][2], regs + IFTU_PLANE_CSC_RGB_CTM_12);
	write32(csc->ctm[2][0], regs + IFTU_PLANE_CSC_RGB_CTM_20);
	write32(csc->ctm[2][1], regs + IFTU_PLANE_CSC_RGB_CTM_21);
	write32(csc->ctm[2][2], regs + IFTU_PLANE_CSC_RGB_CTM_22);
	write32(csc->clamp_max_0, regs + IFTU_PLANE_CSC_RGB_CLAMP_MAX_0);
	write32(csc->clamp_min_0, regs + IFTU_PLANE_CSC_RGB_CLAMP_MIN_0);
	write32(csc->clamp_max_1_2, regs + IFTU_PLANE_CSC_RGB_CLAMP_MAX_1_2);
	write32(csc->clamp_min_1_2, regs + IFTU_PLANE_CSC_RGB_CLAMP_MIN_1_2);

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
