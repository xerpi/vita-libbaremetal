/* SPDX-License-Identifier: MIT */
#ifndef CAMERA_REGS_H
#define CAMERA_REGS_H

#include "utils.h"

/*
 * The two camera ports. Each has a MIPI CSI-2 receiver and an interface that writes the
 * pictures to memory. Both blocks of a port share a gate and a reset,
 * PERVASIVE_DEV_CAMERA0 and 1, and follow PERVASIVE_BASECLK_REG_CAMERA_BUS.
 *
 * Which bits can be written is measured. The names say what the words are likely for,
 * they were not checked with a picture.
 */
#define CSI_BASE(n) ((void *)(0xE3050000 + (n) * 0x10000))
#define CIF_BASE(n) ((void *)(0xE3020000 + (n) * 0x10000))

/* Receiver */
#define CSI_REG_ENABLE	0x000 /* Bit 0 */
#define CSI_REG_UNK_004 0x004 /* Bit 0 */
#define CSI_REG_RECEIVE 0x008 /* Bit 0, after ENABLE, first off at the end */
#define CSI_REG_UNK_00C 0x00C /* Bit 0 */
#define CSI_REG_STATUS	0x014
#define CSI_REG_MODE	0x028 /* 32 bits, all 1 after a reset */
#define CSI_REG_UNK_02C 0x02C /* The same */
#define CSI_REG_UNK_054 0x054 /* 0x20 after a reset, 0 after any write */
#define CSI_REG_UNK_060 0x060 /* Bits 15:8 and 3:0 */
#define CSI_REG_UNK_064 0x064 /* Bits 26, 20, 18, 14, 10 and 2:0 */
#define CSI_REG_UNK_068 0x068 /* Bits 1:0 */
#define CSI_REG_UNK_070 0x070 /* As 0x060 */
#define CSI_REG_UNK_074 0x074 /* As 0x064 */
#define CSI_REG_UNK_078 0x078 /* As 0x068 */
#define CSI_REG_UNK_080 0x080 /* Bit 0 */
#define CSI_REG_UNK_084 0x084 /* Bits 11, 9, 8 and 6:0 */
#define CSI_REG_UNK_088 0x088 /* Bits 12:8 and 4:0 */
#define CSI_REG_INTERRUPT_ENABLE 0x08C /* Bits 22:20, 18:16 and 2:0 */
#define CSI_REG_FORMAT		 0x100 /* Bits 7:0, 0x15 after a reset */

/* Interface. It has a second set of the words from 0x00C to 0x0C0 at + 0x100 */
#define CIF_REG_STOP	      0x000
#define CIF_REG_START	      0x004
#define CIF_REG_STATUS	      0x008
#define CIF_REG_INPUT_FORMAT  0x00C /* Bits 0x03311117 */
#define CIF_REG_UNK_010	      0x010 /* Bits 8, 4 and 0 */
#define CIF_REG_DATA_ORDER    0x014 /* Bits 9:8, 5:4 and 1:0 */
#define CIF_REG_OUTPUT_ENABLE 0x018 /* Bit 0 */
#define CIF_REG_UNK_01C	      0x01C /* Bit 0 */
#define CIF_REG_UNK_020	      0x020 /* Bits 9:8, 4 and 0 */
#define CIF_REG_OUTPUT_FORMAT 0x024 /* Bits 23:16, 8, 4 and 1:0 */
#define CIF_REG_LAST_BUFFER 0x028 /* Bits 5:4 and 1:0, number of the last one */
#define CIF_REG_UNK_02C	    0x02C /* Bits 11:0 */
#define CIF_REG_WINDOW_ENABLE	      0x030 /* Bits 1:0 */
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
#define CIF_REG_CURRENT_BUFFER	 0x090 /* Read only */
#define CIF_REG_UNK_094		 0x094 /* Bits 12:0, 8 after a reset */
#define CIF_REG_FRAME_INFO	 0x0B4 /* Read only */
#define CIF_REG_INTERRUPT_STATUS 0x0BC /* Write 1 to clear */
#define CIF_REG_INTERRUPT_ENABLE 0x0C0 /* Bits 24, 20, 16, 12, 8, 4 and 0 */

#define CIF_STATUS_BUSY	    BIT(0)
#define CIF_INTERRUPT_FRAME BIT(24) /* A picture is complete */

#endif
