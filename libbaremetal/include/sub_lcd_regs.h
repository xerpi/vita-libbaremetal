/* SPDX-License-Identifier: MIT */
#ifndef SUB_LCD_REGS_H
#define SUB_LCD_REGS_H

#include "utils.h"

/*
 * A small display controller for a second LCD with a parallel or serial RGB bus. No
 * console has such a panel, but the controller runs and gives its interrupt. Its clock is
 * PERVASIVE_BASECLK_REG_SUB_LCD_*, the gate and reset PERVASIVE_DEV_SUB_LCD. A read
 * never ends while the clock or the gate is off.
 *
 * All positions have the line in the upper half and the clock in the line in the lower
 * one. The counters go from START to LINES and LINE_CLOCKS.
 *
 * Example at 27 MHz with 59.94 frames a second, 3 clocks for a pixel: LINE_CLOCKS 1575,
 * LINES 286, START 0x00010001, 0x014 0x00810622, 0x01C 0x00040115, 0x024 0x007B0001,
 * 0x02C 0x00010001, 0x030 0x00020627.
 */
#define SUB_LCD_BASE	  ((void *)0xE0800000)
#define SUB_LCD_INTERRUPT 216

#define SUB_LCD_REG_CONTROL	0x000 /* Reads 0 */
#define SUB_LCD_REG_MODE	0x004
#define SUB_LCD_REG_LINE_CLOCKS 0x008 /* 16 bits */
#define SUB_LCD_REG_LINES	0x00C /* Bits 12:0, 28:16 for a second field */
#define SUB_LCD_REG_START	0x010 /* The clock has to be 1 */
/* The picture. First and last in the upper and the lower half, 1 is the first */
#define SUB_LCD_REG_PICTURE_CLOCKS 0x014
#define SUB_LCD_REG_PICTURE_LINES  0x01C
/* Likely the picture of a second field, and the two sync signals */
#define SUB_LCD_REG_UNK_018	   0x018
#define SUB_LCD_REG_UNK_020	   0x020
#define SUB_LCD_REG_UNK_024	   0x024 /* Up to 0x040 */
#define SUB_LCD_REG_UNK_048	   0x048 /* Read only, 1 while it runs */
#define SUB_LCD_REG_POSITION	   0x04C /* Read only */
#define SUB_LCD_REG_STATUS 0x050 /* One bit for each event, write 1 to clear */
#define SUB_LCD_REG_INTERRUPT_ENABLE 0x054 /* The same bits */
/* Where each of the five events comes. In the order of the bits in STATUS */
#define SUB_LCD_REG_EVENT0	     0x058
#define SUB_LCD_REG_EVENT1	     0x05C
#define SUB_LCD_REG_EVENT2	     0x060
#define SUB_LCD_REG_UNK_064  0x064 /* Likely events 1 and 2 of a second field */
#define SUB_LCD_REG_UNK_068  0x068
#define SUB_LCD_REG_EVENT3   0x06C
#define SUB_LCD_REG_EVENT4   0x070
/* Memory side */
#define SUB_LCD_REG_ADDRESS0 0x100
#define SUB_LCD_REG_ADDRESS1 0x104
/* They change how far the reads go in a frame, the units are not known. 16 bits */
#define SUB_LCD_REG_UNK_108  0x108
#define SUB_LCD_REG_UNK_10C  0x10C
#define SUB_LCD_REG_UNK_110  0x110
#define SUB_LCD_REG_FORMAT   0x114
#define SUB_LCD_REG_BUFFER   0x118     /* Read only, bit 0 */
#define SUB_LCD_REG_FLIP     0x11C     /* Bit 0, 0 again once it is taken */
#define SUB_LCD_REG_READ_ADDRESS 0x120 /* Read only, moves with the reads */
#define SUB_LCD_REG_UNK_124	 0x124 /* Read only, 3 while it reads memory */
#define SUB_LCD_REG_UNK_128	 0x128 /* Bits 2:0 */
#define SUB_LCD_REG_LAYER	 0x12C
#define SUB_LCD_REG_BACKGROUND	 0x130 /* Likely, 24 bits */
#define SUB_LCD_REG_UNK_134	 0x134 /* Bits 2:0 */

/*
 * 1 and 3 run, also with bit 3. 0 stops it. All values with bit 0 off or with bit 2 on
 * give no frames.
 */
#define SUB_LCD_CONTROL_RUN BIT(0)

#define SUB_LCD_MODE_SINGLE BIT(0) /* Stop after one frame */
#define SUB_LCD_MODE_UNK_1  BIT(1)
#define SUB_LCD_MODE_UNK_8  BIT(8)

#define SUB_LCD_LOW_MASK  GENMASK(12, 0)  /* Clock in the line, or last */
#define SUB_LCD_HIGH_MASK GENMASK(28, 16) /* Line, or first */

#define SUB_LCD_POSITION_IN_PICTURE BIT(31) /* The line is one of the picture */

/* Events 0, 3 and 4 come in every line without this. 1 and 2 always have a line */
#define SUB_LCD_EVENT_ONE_LINE BIT(30)
/* From line 1 on every LINE lines. No event was seen together with ONE_LINE */
#define SUB_LCD_EVENT_REPEAT   BIT(31)

/* The other two bits have no known use */
#define SUB_LCD_FORMAT_32_BPP \
	BIT(2) /* Twice the bytes in a line, likely 32 for 16 */

#define SUB_LCD_LAYER_ENABLE \
	BIT(0) /* 0 shows the background and reads no memory */
#define SUB_LCD_LAYER_UNK_1 BIT(1) /* Twice the bytes in a frame */

#endif
