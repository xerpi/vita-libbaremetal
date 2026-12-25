/* SPDX-License-Identifier: MIT */
#ifndef SRC_REGS_H
#define SRC_REGS_H

#include "utils.h"

/*
 * The three sample rate converters. Each is a small processor that runs a program of up
 * to 4096 words, so what it does with the sound depends on that program. It runs one
 * instruction per clock of PERVASIVE_BASECLK_REG_SRC. Gates and resets are
 * PERVASIVE_DEV_SRC0 and on. A sound DMA channel moves the samples.
 *
 * A packet for COMMAND: 0 to CONTROL, the words to COMMAND, 1 to CONTROL, then wait
 * until STATUS is 0. To start a program: the packet SRC_COMMAND_STOP, packets with
 * SRC_COMMAND_PROGRAM and up to 256 words each, then the packet SRC_COMMAND_START. All
 * other packets go to the program.
 */
#define SRC_BASE(n) ((void *)(0xE04A0000 + (n) * 0x10000))

#define SRC_REG_COMMAND	     0x000
#define SRC_REG_CONTROL	     0x080 /* 0 in front of a packet, 1 after it */
#define SRC_REG_STATUS	     0x084
#define SRC_REG_VOLUME_LEFT  0x088 /* Likely, bits 24 and 5:0 can be written */
#define SRC_REG_VOLUME_RIGHT 0x08C /* Likely */
/* Requests for the DMA channel of each input and output, see below */
#define SRC_REG_INPUT0_CONTROL	0x090
#define SRC_REG_INPUT1_CONTROL	0x094
#define SRC_REG_OUTPUT_CONTROL	0x098
#define SRC_REG_OUTPUT1_CONTROL 0x09C
#define SRC_REG_UNK_A0	     0x0A0 /* Bits 15:12 can be written, up to 0xAC */
#define SRC_REG_UNK_B0	     0x0B0 /* Bits 4 and 0 */
#define SRC_REG_UNK_C0	     0x0C0 /* Bits 31:8, up to 0xCC */
/* Samples, for the DMA channels */
#define SRC_REG_INPUT0_DATA  0x100
#define SRC_REG_INPUT1_DATA  0x140
#define SRC_REG_OUTPUT_DATA  0x200
#define SRC_REG_OUTPUT1_DATA 0x240

#define SRC_COMMAND_START   0x00
#define SRC_COMMAND_STOP    0x20 /* Ready for a new program */
#define SRC_COMMAND_PROGRAM 0x60

#define SRC_CONTROL_END	  BIT(0)
#define SRC_CONTROL_ABORT BIT(8) /* Ends with an error */

#define SRC_STATUS_ERROR BIT(8) /* 0 when the packet is done */

/* All inputs and outputs that are on usually have both bits */
#define SRC_IO_CONTROL_ENABLE BIT(0)
#define SRC_IO_CONTROL_UNK_16 BIT(16)
#define SRC_IO_CONTROL_UNK_24 BIT(24) /* Only the two inputs */

/*
 * Nine dividers of the audio clock, one for each input, output and clock of the three
 * converters. Each gives the program one interrupt per sample. They take the 24.576 or
 * 22.5792 MHz itself, PERVASIVE_BASECLK_AUDIO_HALF changes nothing here. I2S and S/PDIF
 * do not use them.
 *
 * Never read here while all three gates are off or all three resets are on, the read
 * does not end. One converter that is on is enough.
 *
 * A divider makes COUNT periods with the first word, then COUNT with the second one,
 * and starts again. One period is DIVISOR audio clocks, from 16 to 4095. 48 kHz is 512,
 * once in both words. 44.1 kHz from 24.576 MHz is 41 times 558 and 106 times 557.
 */
#define SRC_CLOCK_BASE ((void *)0xE04DC000)

/*
 * One bit for each divider. A divider with a COUNT of 0 turns its own bit off, and good
 * words alone do not turn it on again.
 */
#define SRC_CLOCK_REG_ENABLE  0x000
#define SRC_CLOCK_REG_UNK_004 0x004 /* Bits 0x3F3F3F can be written */
/* The word 0 or 1, reads 0 while the divider is off */
#define SRC_CLOCK_REG_DIVIDER(divider, word) \
	(0x008 + 8 * (divider) + 4 * (word))
#define SRC_CLOCK_REG_UNK_074 0x074 /* Bits 1:0 */
#define SRC_CLOCK_REG_UNK_078 0x078 /* Bits 7:4 and 0 */
#define SRC_CLOCK_REG_UNK_07C 0x07C /* All bits, also 0x80 and 0x84 */
#define SRC_CLOCK_REG_UNK_088 0x088 /* Bits 3:0 */
/* One bit for each divider, reads 0. New words count from here or from ENABLE on */
#define SRC_CLOCK_REG_RESTART 0x100

/* Number of a divider. OTHER is the third interrupt of the program */
#define SRC_CLOCK_DIVIDER_INPUT(n)  (3 * (n) + 0)
#define SRC_CLOCK_DIVIDER_OUTPUT(n) (3 * (n) + 1)
#define SRC_CLOCK_DIVIDER_OTHER(n)  (3 * (n) + 2)

#define SRC_CLOCK_DIVIDER_DIVISOR_MASK GENMASK(11, 0)
#define SRC_CLOCK_DIVIDER_COUNT_MASK   GENMASK(23, 16)

#endif
