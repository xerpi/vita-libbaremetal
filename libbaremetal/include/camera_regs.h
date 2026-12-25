/* SPDX-License-Identifier: MIT */
#ifndef CAMERA_REGS_H
#define CAMERA_REGS_H

#include "utils.h"

/*
 * The two camera ports. Each has a MIPI CSI-2 receiver and an interface that writes the
 * pictures to memory. Both blocks of a port share a gate and a reset,
 * PERVASIVE_DEV_CAMERA0 and 1, and follow PERVASIVE_BASECLK_REG_CAMERA_BUS.
 *
 * Measured on port 1 with a camera that sends YCbCr422 at 640x480 and 30 frames a second.
 * UNK words take a value but change nothing in such a picture.
 *
 * Start: the receiver with ENABLE, RECEIVE and the camera first, then the words of the
 * interface, OUTPUT_ENABLE and START. INPUT_FORMAT is only safe to change while the
 * interface is stopped. If it stays busy after STOP, only the reset of the port helps.
 */
#define CSI_BASE(n) ((void *)(0xE3050000 + (n) * 0x10000))
#define CIF_BASE(n) ((void *)(0xE3020000 + (n) * 0x10000))

/* Receiver */
#define CSI_REG_ENABLE	0x000 /* Bit 0 */
#define CSI_REG_UNK_004 0x004 /* Bit 0 */
#define CSI_REG_RECEIVE 0x008 /* Bit 0, after ENABLE, first off at the end */
#define CSI_REG_UNK_00C 0x00C /* Bit 0 */
/* Changes all the time while packets arrive, also 0x018 */
#define CSI_REG_STATUS	0x014
#define CSI_REG_HEADER	0x01C /* Read only, header of the last packet */
#define CSI_REG_FRAMES	0x020 /* Read only, bits 31:16 count the frames */
#define CSI_REG_UNK_028 0x028 /* 32 bits, all 1 after a reset */
#define CSI_REG_UNK_02C 0x02C /* The same */
/* More bits with a wrong TIMING, 0 after any write */
#define CSI_REG_ERRORS	0x054
#define CSI_REG_UNK_060 0x060	       /* Bits 15:8 and 3:0 */
#define CSI_REG_UNK_064 0x064	       /* Bits 26, 20, 18, 14, 10 and 2:0 */
#define CSI_REG_UNK_068 0x068	       /* Bits 1:0 */
#define CSI_REG_UNK_070 0x070	       /* As 0x060 */
#define CSI_REG_UNK_074 0x074	       /* As 0x064 */
#define CSI_REG_UNK_078 0x078	       /* As 0x068 */
#define CSI_REG_UNK_080 0x080	       /* Bit 0 */
#define CSI_REG_UNK_084 0x084	       /* Bits 11, 9, 8 and 6:0 */
#define CSI_REG_UNK_088 0x088	       /* Bits 12:8 and 4:0 */
#define CSI_REG_INTERRUPT_ENABLE 0x08C /* Bits 22:20, 18:16 and 2:0 */
/*
 * Bits 7:0, 0x15 after a reset. Packets arrive with 0x08 to 0x20, with other values none.
 * Likely the settle time of the lanes.
 */
#define CSI_REG_TIMING		 0x100

/* As in MIPI CSI-2, 0x1E is YCbCr422 */
#define CSI_HEADER_DATA_TYPE_MASK  GENMASK(7, 0)
/* Bytes, or the number of the frame */
#define CSI_HEADER_WORD_COUNT_MASK GENMASK(23, 8)
#define CSI_HEADER_ECC_MASK	   GENMASK(31, 24)

/* Interface. The words from 0x008 to 0x0C0 can be read at + 0x100 too */
#define CIF_REG_STOP	     0x000
#define CIF_REG_START	     0x004
#define CIF_REG_STATUS	     0x008
#define CIF_REG_INPUT_FORMAT 0x00C
#define CIF_REG_UNK_010	     0x010 /* Bits 8, 4 and 0. No picture with 8 or 4 */
#define CIF_REG_RANGE	     0x014
#define CIF_REG_OUTPUT_ENABLE	      0x018 /* Bit 0 */
#define CIF_REG_UNK_01C		      0x01C /* Bit 0 */
#define CIF_REG_UNK_020		      0x020 /* Bits 9:8, 4 and 0 */
#define CIF_REG_OUTPUT_FORMAT	      0x024
/* Bits 1:0, 0 to 2. Bits 5:4 change nothing */
#define CIF_REG_LAST_BUFFER	      0x028
#define CIF_REG_UNK_02C		      0x02C /* Bits 11:0 */
#define CIF_REG_UNK_030		      0x030 /* Bits 1:0 */
/*
 * The part of the picture that is written, in pixels and lines. A line that ends before
 * WIDTH loses its last pixels up to a multiple of 128 and the next one goes right after it.
 */
#define CIF_REG_WINDOW_WIDTH	      0x034 /* Bits 12:0 */
#define CIF_REG_WINDOW_LEFT	      0x038 /* Bits 13:0 */
#define CIF_REG_WINDOW_HEIGHT	      0x03C /* Bits 12:0 */
#define CIF_REG_WINDOW_TOP	      0x040 /* Bits 12:0 */
#define CIF_REG_UNK_044		      0x044 /* 32 bits */
#define CIF_REG_UNK_048		      0x048 /* Bits 12:0 */
/* Up to three buffers with one plane for Y or the packed picture and two for chroma */
#define CIF_REG_ADDRESS		      0x04C
#define CIF_REG_PITCH		      0x050		    /* Bits 14:0 */
#define CIF_REG_CHROMA_ADDRESS(plane) (0x054 + 4 * (plane)) /* 0 and 1 */
#define CIF_REG_CHROMA_PITCH	      0x05C		    /* Bits 13:0 */
#define CIF_REG_UNK_060		      0x060 /* Bits 10:0, also 0x068 */
#define CIF_REG_UNK_064		      0x064 /* Bits 12:0, also 0x06C */
#define CIF_REG_UNK_070		      0x070 /* 32 bits */
#define CIF_REG_UNK_074		      0x074 /* Bits 13:0 */
/* Buffer 1 and 2: the address of plane 0 to 2 */
#define CIF_REG_BUFFER_ADDRESS(buffer, plane) \
	(0x078 + 0xC * ((buffer) - 1) + 4 * (plane))
#define CIF_REG_UNK_090	       0x090 /* Read only, stays 0 with three buffers */
/* Bits 12:0, 8 after a reset. Up to HEIGHT */
#define CIF_REG_INTERRUPT_LINE 0x094
#define CIF_REG_CURRENT_LINE   0x0A8   /* Read only */
#define CIF_REG_FINISHED_BUFFER	 0x0B4 /* Read only, 1 for buffer 0 */
/* Read only, bytes of the last frame with INPUT_RAW */
#define CIF_REG_RAW_BYTES	 0x0B8
#define CIF_REG_INTERRUPT_STATUS 0x0BC /* Write 1 to clear */
#define CIF_REG_INTERRUPT_ENABLE 0x0C0 /* Bits 24, 20, 16, 12, 8, 4 and 0 */

#define CIF_STATUS_BUSY BIT(0)

/* Every other type gives no picture */
#define CIF_INPUT_TYPE_MASK GENMASK(2, 0)
#define CIF_INPUT_YCBCR422  1
#define CIF_INPUT_RAW	    2 /* All bytes one after the other, without lines */
#define CIF_INPUT_8_BPP	    3
/* Bytes 0 and 2 change places, byte 3 becomes ALPHA */
#define CIF_INPUT_32_BPP    4
#define CIF_INPUT_UNK_4	    BIT(4)  /* No picture */
#define CIF_INPUT_ORDER	    BIT(8)  /* Without it the bytes are mixed up */
#define CIF_INPUT_16_BIT    BIT(12) /* Without it every second byte is lost */
/* Swaps the bytes of each pair, UYVY and YUYV */
#define CIF_INPUT_SWAP	    BIT(16)
#define CIF_INPUT_ENABLE    GENMASK(21, 20) /* No picture without both */

/* One bit each. With both the two results are combined with OR */
#define CIF_RANGE_CLAMP	 BIT(8) /* Y to 16 to 235 */
/* 16 to 235 becomes 0 to 255. Other values wrap around */
#define CIF_RANGE_EXPAND BIT(9)

/* Only for CIF_INPUT_YCBCR422, 2 is the same as 0 and 3 gives no picture */
#define CIF_OUTPUT_TYPE_MASK  GENMASK(1, 0)
#define CIF_OUTPUT_PLANAR     0 /* Y, U and V, all lines of the chroma planes */
#define CIF_OUTPUT_UYVY	      1
#define CIF_OUTPUT_ALPHA_MASK GENMASK(23, 16) /* For CIF_INPUT_32_BPP */

#define CIF_INTERRUPT_LINE  BIT(20) /* CURRENT_LINE is INTERRUPT_LINE */
#define CIF_INTERRUPT_FRAME BIT(24) /* A picture is complete */

#endif
