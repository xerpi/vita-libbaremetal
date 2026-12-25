/* SPDX-License-Identifier: MIT */
#ifndef I2S_REGS_H
#define I2S_REGS_H

#include "utils.h"

/*
 * The I2S ports, for the audio codec and other chips with digital sound. Each has a
 * gate and a reset of its own, PERVASIVE_DEV_I2S0 and on. There is no port 6, a read at
 * 0xE0480000 is a bus error.
 *
 * Ports 3 and 5 give the clock: 0, 1 and 7 only run while port 3 is set up, 2 and 4
 * only with port 5. Ports 0, 1 and 2 receive, 4 and 7 send. Port 7 goes to the audio
 * codec of the handhelds.
 *
 * The clock is the audio clock of the clock generator, 24.576 or 22.5792 MHz, half of
 * it with PERVASIVE_BASECLK_AUDIO_HALF. A frame always has 32 bit clocks, 16 for each
 * channel, and CLOCK_DIVIDER sets how many audio clocks a frame takes.
 *
 * The buffer holds 64 words in two halves of 32. An output sends whole halves only: 33
 * to 63 words send the first 32.
 *
 * To send on port 7: set FORMAT of port 3 to I2S_FORMAT_DEFAULT, then FORMAT, SLAVE,
 * TRANSFER_ENABLE, TRANSFER_MODE and START of port 7, then write words to DATA.
 */
#define I2S0_BASE ((void *)0xE0420000)
#define I2S1_BASE ((void *)0xE0430000)
#define I2S2_BASE ((void *)0xE0440000)
#define I2S3_BASE ((void *)0xE0450000)
#define I2S4_BASE ((void *)0xE0470000)
#define I2S5_BASE ((void *)0xE0460000)
#define I2S7_BASE ((void *)0xE0490000)

#define I2S_REG_CONTROL		0x04 /* Reads 0 */
#define I2S_REG_STATE		0x08 /* Read only */
#define I2S_REG_UNK_0C		0x0C /* Read only, 0x101 */
#define I2S_REG_FORMAT		0x10
#define I2S_REG_STATUS		0x14
#define I2S_REG_CLOCK		0x18
#define I2S_REG_TRANSFER_MODE	0x20 /* Bits 1:0, see below */
#define I2S_REG_TRANSFER_ENABLE 0x24 /* Bit 0, see below */
#define I2S_REG_LEVEL		0x28 /* Read only, likely words in the buffer */
#define I2S_REG_UNK_D8		0xD8 /* Read only, 1. Also 0xDC and 0xF4 */
#define I2S_REG_UNK_E0		0xE0 /* Bits 9:0 can be written */
#define I2S_REG_UNK_E4		0xE4 /* Bits 19:0 */
#define I2S_REG_UNK_E8		0xE8 /* Bits 25:16 and 9:0 */
#define I2S_REG_UNK_EC		0xEC /* Bits 19:0 */
#define I2S_REG_UNK_F0		0xF0 /* Bits 15:0 */
#define I2S_REG_INTERRUPT_CONTROL \
	0xF8 /* Bits 2:0, likely one for each status bit */
#define I2S_REG_DATA 0x100

#define I2S_CONTROL_START BIT(0)
#define I2S_CONTROL_STOP  BIT(8) /* Likely, written in front of a start */

#define I2S_STATE_RUNNING BIT(1) /* The port is started and has a clock */

/*
 * Bits 4:0, 11 and 16 change nothing in the clocks and in the use of the buffer, so
 * they are likely about the place of the bits on the wire. Not measured.
 */
#define I2S_FORMAT_UNK_4_0_MASK	      GENMASK(4, 0)
/* A word is one sample of one channel, not two of 16 bits. Not on port 3 */
#define I2S_FORMAT_WORD_PER_CHANNEL   BIT(5)
/* No frames then, on the port itself or on the one that gives its clock */
#define I2S_FORMAT_NO_CLOCK	      BIT(8)
#define I2S_FORMAT_UNK_11	      BIT(11)
/* Audio clocks for one frame. Only the one of the port that gives the clock counts */
#define I2S_FORMAT_CLOCK_DIVIDER_MASK GENMASK(13, 12)
#define I2S_FORMAT_CLOCK_DIVIDER_256  0
#define I2S_FORMAT_CLOCK_DIVIDER_384  1
#define I2S_FORMAT_CLOCK_DIVIDER_512  2 /* 48 or 44.1 kHz */
#define I2S_FORMAT_CLOCK_DIVIDER_1024 3
#define I2S_FORMAT_UNK_16	      BIT(16)
#define I2S_FORMAT_DEFAULT                          \
	(FIELD_PREP(I2S_FORMAT_CLOCK_DIVIDER_MASK,  \
		    I2S_FORMAT_CLOCK_DIVIDER_512) | \
	 I2S_FORMAT_UNK_11 | FIELD_PREP(I2S_FORMAT_UNK_4_0_MASK, 0x10))

/* Input: 32 words came. Output: always 1 */
#define I2S_STATUS_READY    BIT(0)
/* Input: 65 words came and none was read. Output: a word more than fits */
#define I2S_STATUS_OVERFLOW BIT(1)
/* Output: the last whole half is sent. Only after a first half */
#define I2S_STATUS_EMPTY    BIT(2)

/*
 * 7 after a reset. No value changes the clock. A port that takes the clock of another
 * one usually has 1 here, together with TRANSFER_ENABLE at 1 and TRANSFER_MODE at 2 for
 * an output, but a port also sends with all of them at 0.
 */
#define I2S_CLOCK_UNK_2_0_MASK GENMASK(2, 0)
#define I2S_CLOCK_UNK_16       BIT(16)

#endif
