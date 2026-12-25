/* SPDX-License-Identifier: MIT */
#ifndef IFTU_H
#define IFTU_H

#include <stdint.h>

enum iftu_bus {
	IFTU_BUS_0 = 0,
	IFTU_BUS_1 = 1,
	IFTU_BUS_OLED_LCD = IFTU_BUS_0,
	IFTU_BUS_HDMI = IFTU_BUS_1,
};

/*
 * What happens to a picture. The numbers are register offsets in the block of a
 * plane, b+ is an offset in its bank (0x200 or 0x300).
 *
 *   DRAM: colour planes 0 to 2 at b+00 b+04 b+08, for the odd lines of two half
 *         pictures (0x090 = 1) at b+20 b+24 b+28
 *     |
 *     v
 *   FETCH    format b+40, size b+44 b+48, bytes after a row b+54 b+58
 *     |      burst length and reads at a time 0x058
 *     v
 *   CROP     top, bottom, left and right b+60 to b+6C, these pixels get the
 *     |      background colour 0x080 to 0x088
 *     v
 *   SCALE    step b+C0 b+C4, start b+D0 b+D4, nearest or bilinear 0x180. Cb
 *     |      and Cr of 4:2:0 and 4:2:2 are always bilinear. The step is
 *     |      source / output in 16.16, from 0x4000 (4 times larger, IFTU2:
 *     |      0x2000) to 0x7FFFF, a smaller one stops the plane
 *     v
 *   PLACE    position b+C8 b+CC, output size b+A4 b+A8, the background colour
 *     |      is around the picture
 *     |
 *     +---------------------+----------------------+
 *     | source: RGB         | source: YCbCr        | source and output of
 *     | output: YCbCr       | output: RGB          | the same kind
 *     v                     v                      |
 *   CSC RGB               CSC YCBCR                |
 *   0x130 to 0x168        0x104 to 0x12C           | no matrix
 *   matrix, + offset,     - offset, matrix,        |
 *   clamp                 clamp to 0 to 3FF        |
 *     |                     |                      |
 *     +---------------------+----------------------+
 *     |      output format b+A0
 *     v
 *   BLEND    A * factor A + B * factor B, on with bit 0 of the control page
 *     |      0x04, factors in its 0x20. Alpha 0x08C, for B also the one of each
 *     |      pixel (0x0A0)
 *     v
 *   DSI head
 *
 * IFTU2 has the same steps up to the output format and writes to the DRAM at
 * b+80 b+84 b+88 instead, with 0x08C as the alpha.
 *
 * All steps work with 10 bits. Smaller source values get their high bits again
 * as the low ones, smaller output values lose the low bits:
 *
 *   p = n * step + start * 256             n: output pixel, p: 16.16
 *   p = p & ~0xFFFF                        nearest
 *   q = p, (p - 0x8000) >> 1               Cb and Cr with half the samples,
 *                                          p >> 1 for x with 0x100 = 1
 *   i = q + 0x80, x = i >> 16, f = i >> 8 & 0xFF
 *   ((a * (256 - f) + b * f) * (256 - g) +
 *    (c * (256 - f) + d * f) * g) >> 16    a, b: x and x + 1, c, d: next line
 *   (m0 * v0 + m1 * v1 + m2 * v2 + 256) >> 9     matrix, 512 is 1.0
 *   w = alpha + (alpha >> 7), 256 - w      factors alpha and 1 - alpha
 *   (A * wa + B * wb) >> 8                 blending, at most 0x3FF
 *
 * Cb and Cr that are copied from one 4:2:0 or 4:2:2 picture to another with the
 * same size do not go through the filter.
 */

/*
 * The two display planes of a bus, B is on top of A. The colour planes of a
 * picture (Y, Cb and Cr) have numbers and are always called colour planes.
 */
enum iftu_plane {
	IFTU_PLANE_A = 0,
	IFTU_PLANE_B = 1
};

/*
 * Each plane has two configuration banks. The plane shows the selected bank,
 * a newly selected one takes over at the next frame. Loading the bank that is
 * not on screen and then selecting it changes the picture without tearing.
 */
enum iftu_bank {
	IFTU_BANK_0 = 0,
	IFTU_BANK_1 = 1
};

/*
 * Where the Cb and Cr samples of the 4:2:0 and 4:2:2 formats are from left to
 * right. Between the lines of 4:2:0 they are always in the middle.
 */
enum iftu_chroma_position {
	IFTU_CHROMA_CENTER = 0, /* Between the two pixels, as in JPEG */
	IFTU_CHROMA_LEFT = 1,	/* On the left pixel, as in H.264 and MPEG-2 */
};

/*
 * Pixel formats, with the names of Linux (DRM_FORMAT_*): a little endian word with
 * the first letter in the highest bits. X is for bits that are not used. Plane B
 * can take its alpha from the pixels (IFTU_PLANE_ALPHA_PIXEL), then the X of
 * XBGR8888 and XRGB8888 is the alpha, as in ABGR8888 and ARGB8888.
 *
 * The YCbCr formats can hold any other three components too. For the matrix it
 * only matters which kind a format is, RGB or YCbCr.
 */
enum iftu_pixelformat : uint32_t {
	/* RGB, 2 bytes */
	IFTU_PIXELFORMAT_BGR565 = 0x01,
	IFTU_PIXELFORMAT_RGB565 = 0x02,
	IFTU_PIXELFORMAT_ABGR1555 = 0x04,
	IFTU_PIXELFORMAT_ARGB1555 = 0x08,
	/* RGB, 4 bytes */
	IFTU_PIXELFORMAT_XBGR8888 = 0x10, /* R in bits 0 to 7 */
	IFTU_PIXELFORMAT_XRGB8888 = 0x20, /* B in bits 0 to 7 */
	IFTU_PIXELFORMAT_ABGR2101010 = 0x40,
	IFTU_PIXELFORMAT_ARGB2101010 = 0x80,
	/* RGB, 3 colour planes: R, G, B */
	IFTU_PIXELFORMAT_BGRP = 0x100,
	/* YCbCr 4:4:4, 4 bytes. U is Cb and V is Cr */
	IFTU_PIXELFORMAT_XYUV8888 = 0x1000, /* Cr in bits 0 to 7 */
	IFTU_PIXELFORMAT_XVUY8888 = 0x2000, /* Y in bits 0 to 7 */
	IFTU_PIXELFORMAT_AYUV2101010 = 0x4000,
	IFTU_PIXELFORMAT_AVUY2101010 = 0x8000,
	/* YCbCr 4:2:0, 2 colour planes: Y, Cb and Cr interleaved */
	IFTU_PIXELFORMAT_NV12 = 0x10000,
	/* YCbCr 4:2:0 and 4:2:2, 3 colour planes: Y, Cb, Cr */
	IFTU_PIXELFORMAT_YUV420 = 0x20000,
	IFTU_PIXELFORMAT_YUV422 = 0x200000,
};

/* The vitasdk SceIftuFrameBuf, with a pitch instead of the padding */
struct iftu_framebuf {
	/* One per colour plane, the packed formats only have number 0 */
	uint32_t paddr0;
	uint32_t paddr1;
	uint32_t paddr2;
	enum iftu_pixelformat pixelformat;
	uint32_t width;
	uint32_t height;
	/*
	 * In pixels, at least the width aligned to 16. The colour planes Cb
	 * and Cr of YUV420 and YUV422 have half of it.
	 */
	uint32_t pitch;
};

/*
 * The vitasdk SceIftuCscParams. Components 0, 1 and 2 are R, G and B or Y, Cb
 * and Cr. The offset is added after the matrix for a source in RGB, and
 * subtracted before it for one in YCbCr. The clamp fields are only used for a
 * source in RGB, the other result is always clamped to 0 to 0x3FF.
 */
struct iftu_csc_params {
	uint32_t offset_0;	/* 10-bit integer, component 0 */
	uint32_t offset_1_2;	/* 10-bit integer, components 1 and 2 */
	uint32_t clamp_max_0;	/* 10-bit integer, component 0 */
	uint32_t clamp_min_0;	/* 10-bit integer, component 0 */
	uint32_t clamp_max_1_2; /* 10-bit integer, components 1 and 2 */
	uint32_t clamp_min_1_2; /* 10-bit integer, components 1 and 2 */
	uint32_t ctm[3][3];	/* [out][in], S3.9 fixed point format */
};

/*
 * Blending modes for iftu_bus_alpha_blending_control(). The picture of the bus is
 * plane A * factor A + plane B * factor B, and B is on top of A.
 */
#define IFTU_BLENDING(factor_a, factor_b)      ((factor_a) << 2 | (factor_b))
/* Values of factor A */
#define IFTU_BLENDING_FACTOR_A_1_MINUS_ALPHA_B 0
#define IFTU_BLENDING_FACTOR_A_ALPHA_B	       1
#define IFTU_BLENDING_FACTOR_A_1_MINUS_ALPHA_A 2
#define IFTU_BLENDING_FACTOR_A_ALPHA_A	       3
/* Values of factor B, in another order */
#define IFTU_BLENDING_FACTOR_B_ALPHA_B	       0
#define IFTU_BLENDING_FACTOR_B_1_MINUS_ALPHA_B 1
#define IFTU_BLENDING_FACTOR_B_ALPHA_A	       2
#define IFTU_BLENDING_FACTOR_B_1_MINUS_ALPHA_A 3
/* A * (1 - alpha B) + B * alpha B, the colours of B are as they are */
#define IFTU_BLENDING_COVERAGE                                \
	IFTU_BLENDING(IFTU_BLENDING_FACTOR_A_1_MINUS_ALPHA_B, \
		      IFTU_BLENDING_FACTOR_B_ALPHA_B)
/* A * alpha B + B * (1 - alpha B), alpha B counts the other way round */
#define IFTU_BLENDING_COVERAGE_SWAPPED                \
	IFTU_BLENDING(IFTU_BLENDING_FACTOR_A_ALPHA_B, \
		      IFTU_BLENDING_FACTOR_B_1_MINUS_ALPHA_B)
/*
 * A * (1 - alpha B) + B * alpha A. With alpha A at 255 this is for a plane B with
 * colours that are multiplied with their alpha already.
 */
#define IFTU_BLENDING_PREMULTIPLIED                           \
	IFTU_BLENDING(IFTU_BLENDING_FACTOR_A_1_MINUS_ALPHA_B, \
		      IFTU_BLENDING_FACTOR_B_ALPHA_A)

/*
 * Plane alpha from 0 to 255, or IFTU_PLANE_ALPHA_PIXEL for the alpha of each pixel.
 * Only plane B has that, for plane A it is an alpha of 0.
 */
#define IFTU_PLANE_ALPHA_PIXEL 256

void iftu_bus_enable(enum iftu_bus bus);
/*
 * Scan out the planes of the bus one field at a time, for an interlaced head.
 * Without it each field fetches the whole frame and the picture breaks up.
 */
void iftu_bus_set_interlaced(enum iftu_bus bus, bool interlaced);
void iftu_plane_select_bank(enum iftu_bus bus, enum iftu_plane plane,
			    enum iftu_bank bank);
/* The bank last selected, it may not be on screen yet */
enum iftu_bank iftu_plane_get_selected_bank(enum iftu_bus bus,
					    enum iftu_plane plane);
/* The bank the plane is scanning out now */
enum iftu_bank iftu_plane_get_scanout_bank(enum iftu_bus bus,
					   enum iftu_plane plane);
void iftu_bus_alpha_blending_control(enum iftu_bus bus, uint32_t ctrl);

void iftu_plane_set_alpha(enum iftu_bus bus, enum iftu_plane plane,
			  uint32_t alpha);
/*
 * The colour where a plane has no picture, 10-bit integers in the colour space of
 * its pixels: 0, 0, 0 is black in RGB, 0x40, 0x200, 0x200 in limited range YCbCr
 */
void iftu_plane_set_background(enum iftu_bus bus, enum iftu_plane plane,
			       uint32_t c0, uint32_t c1, uint32_t c2);
void iftu_plane_set_chroma_position(enum iftu_bus bus, enum iftu_plane plane,
				    enum iftu_chroma_position position);
void iftu_plane_set_csc_ycbcr(enum iftu_bus bus, enum iftu_plane plane,
			      const struct iftu_csc_params *csc);
void iftu_plane_set_csc_rgb(enum iftu_bus bus, enum iftu_plane plane,
			    const struct iftu_csc_params *csc);

/*
 * RGB goes through the matrix of iftu_plane_set_csc_rgb(), NV12, YUV420 and
 * YUV422 through the one of iftu_plane_set_csc_ycbcr(), and the YCbCr formats
 * with 4 bytes through none.
 */
void iftu_plane_load_bank(enum iftu_bus bus, enum iftu_plane plane,
			  enum iftu_bank bank, const struct iftu_framebuf *fb,
			  uint32_t dst_x, uint32_t dst_y, uint32_t dst_w,
			  uint32_t dst_h);
void iftu_plane_set_bank_enabled(enum iftu_bus bus, enum iftu_plane plane,
				 enum iftu_bank bank, bool enabled);

#endif
