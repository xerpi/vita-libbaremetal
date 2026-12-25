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

/* Pixel format names as in the vitasdk SceIftuPixelformat */
enum iftu_pixelformat : uint32_t {
	IFTU_PIXELFORMAT_BGR565 = 0x01,
	IFTU_PIXELFORMAT_RGB565 = 0x02,
	IFTU_PIXELFORMAT_BGRA5551 = 0x04,
	IFTU_PIXELFORMAT_RGBA5551 = 0x08,
	/* R in bits 0 to 7, G in 8 to 15 and B in 16 to 23 */
	IFTU_PIXELFORMAT_BGRX8888 = 0x10,
	IFTU_PIXELFORMAT_RGBX8888 = 0x20,
	IFTU_PIXELFORMAT_BGRA1010102 = 0x40,
	IFTU_PIXELFORMAT_RGBA1010102 = 0x80,
	IFTU_PIXELFORMAT_BGRP = 0x100, /* 3 colour planes: R, G, B */
	IFTU_PIXELFORMAT_RGBX8888_MULT = 0x1000,
	IFTU_PIXELFORMAT_BGRX8888_MULT = 0x2000,
	IFTU_PIXELFORMAT_RGBA1010102_MULT = 0x4000,
	IFTU_PIXELFORMAT_BGRA1010102_MULT = 0x8000,
	IFTU_PIXELFORMAT_NV12 =
		0x10000, /* 2 colour planes: Y, Cb and Cr interleaved */
	IFTU_PIXELFORMAT_YUV420 = 0x20000,  /* 3 colour planes: Y, Cb, Cr */
	IFTU_PIXELFORMAT_YUV422 = 0x200000, /* 3 colour planes: Y, Cb, Cr */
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
 * subtracted before it for one in YCbCr, which has no clamp.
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

/* Blending modes for iftu_bus_alpha_blending_control() */
#define IFTU_BLENDING_NORMAL	  0
#define IFTU_BLENDING_SUBTRACTIVE 0x1
#define IFTU_BLENDING_ADDITIVE	  0x2

/* Plane alpha from 0 to 255, or IFTU_PLANE_ALPHA_OPAQUE to disable alpha blending */
#define IFTU_PLANE_ALPHA_OPAQUE 256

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
void iftu_plane_set_csc_enabled(enum iftu_bus bus, enum iftu_plane plane,
				bool enabled);
void iftu_plane_set_csc_ycbcr(enum iftu_bus bus, enum iftu_plane plane,
			      const struct iftu_csc_params *csc);
void iftu_plane_set_csc_rgb(enum iftu_bus bus, enum iftu_plane plane,
			    const struct iftu_csc_params *csc);

/*
 * The plain RGB formats go through the matrix of iftu_plane_set_csc_rgb(),
 * NV12, YUV420 and YUV422 through the one of iftu_plane_set_csc_ycbcr(), and
 * the _MULT formats through none.
 */
void iftu_plane_load_bank(enum iftu_bus bus, enum iftu_plane plane,
			  enum iftu_bank bank, const struct iftu_framebuf *fb,
			  uint32_t dst_x, uint32_t dst_y, uint32_t dst_w,
			  uint32_t dst_h);
void iftu_plane_set_bank_enabled(enum iftu_bus bus, enum iftu_plane plane,
				 enum iftu_bank bank, bool enabled);

#endif
