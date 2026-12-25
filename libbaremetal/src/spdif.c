/* SPDX-License-Identifier: MIT */
#include "spdif.h"
#include "pervasive.h"
#include "timer.h"
#include "utils.h"

/*
 * The S/PDIF output, for the sound of the HDMI chip. Gate and reset are
 * PERVASIVE_DEV_SPDIF. The sample rate is the audio clock of the clock generator / 512
 * and RATE_DIVIDER, half of it with PERVASIVE_BASECLK_AUDIO_HALF.
 *
 * The buffer holds 1024 words, 16 blocks of 64. A word is one frame, 16 bits for each
 * channel. Sending starts with the first full block and then goes on also without new
 * samples. Before that the receiver sees half of the rate. A block more than fits and
 * only one block is sent.
 */
#define SPDIF_BASE ((void *)0xE04D0000)

#define SPDIF_REG_CONTROL	0x0000 /* Bit 0 can be written */
#define SPDIF_REG_BLOCKS	0x0004 /* Read only */
#define SPDIF_REG_UNK_10	0x0010 /* Bits 1:0 can be written */
#define SPDIF_REG_UNK_14	0x0014 /* Bits 23, 11 and 7 */
#define SPDIF_REG_OUTPUT_ENABLE 0x001C /* Bit 0 */
#define SPDIF_REG_UNK_24	0x0024 /* Bits 10:8, 6:4 and 2:0 */
#define SPDIF_REG_UNK_28	0x0028 /* As 0x24 in both halves */
#define SPDIF_REG_UNK_2C 0x002C /* Bits 22:16, 14:8, 6:0. Also 0x30, 0x34 */
#define SPDIF_REG_TRANSMIT_CONTROL 0x2000
#define SPDIF_REG_UNK_2004 \
	0x2004 /* Bits 0xF1F0FD00, 0x00100C00 after a reset */
#define SPDIF_REG_CLOCK_CONTROL	 0x3000 /* Bit 0 can be written */
/*
 * Bits 0x8EF11BE0 can be written, 0x00110000 after a reset. The words behind it are
 * likely the channel status and user bits of a block of 192 frames.
 */
#define SPDIF_REG_CONFIG_CONTROL 0x3200
#define SPDIF_REG_CONFIG(n)	 (0x3204 + 4 * (n)) /* 18 words */
#define SPDIF_REG_UNK_324C	 0x324C		    /* Bit 0 can be written */
#define SPDIF_REG_DATA		 0x8000

/* Both count modulo 8 */
#define SPDIF_BLOCKS_WRITTEN_MASK GENMASK(2, 0)
#define SPDIF_BLOCKS_SENT_MASK	  GENMASK(6, 4)

/* The receiver finds no rate with the values from 4 on */
#define SPDIF_TRANSMIT_RATE_DIVIDER_MASK GENMASK(23, 20)
#define SPDIF_TRANSMIT_RATE_DIVIDER_1	 0
#define SPDIF_TRANSMIT_RATE_DIVIDER_2	 1
#define SPDIF_TRANSMIT_RATE_DIVIDER_4	 2
#define SPDIF_TRANSMIT_RATE_DIVIDER_6	 3

#define SPDIF_RESET_US 5

/* A block of 64 frames */
#define SPDIF_BLOCK_SIZE 256

/* What CONFIG_CONTROL gets around the write of the CONFIG words, unknown bits */
#define SPDIF_CONFIG_CONTROL_WRITE 0x00000001
#define SPDIF_CONFIG_CONTROL_DONE  0x00400000
#define SPDIF_CONFIG_CONTROL_START 0x80400000

#define SPDIF_CONFIG_COUNT    18
/* The only word that is not 0 */
#define SPDIF_CONFIG_12_VALUE 0x001F0040

void spdif_start(void)
{
	pervasive_spdif_clock_enable();
	pervasive_spdif_reset_enable();
	udelay(SPDIF_RESET_US);
	pervasive_spdif_reset_disable();

	write32(SPDIF_CONFIG_CONTROL_WRITE,
		SPDIF_BASE + SPDIF_REG_CONFIG_CONTROL);
	write32(FIELD_PREP(SPDIF_TRANSMIT_RATE_DIVIDER_MASK,
			   SPDIF_TRANSMIT_RATE_DIVIDER_1),
		SPDIF_BASE + SPDIF_REG_TRANSMIT_CONTROL);
	write32(0, SPDIF_BASE + SPDIF_REG_CLOCK_CONTROL);
	for (int i = 0; i < SPDIF_CONFIG_COUNT; i++) {
		write32(i == 12 ? SPDIF_CONFIG_12_VALUE : 0,
			SPDIF_BASE + SPDIF_REG_CONFIG(i));
	}
	write32(SPDIF_CONFIG_CONTROL_DONE,
		SPDIF_BASE + SPDIF_REG_CONFIG_CONTROL);
	write32(0, SPDIF_BASE + SPDIF_REG_CONTROL);
	write32(SPDIF_CONFIG_CONTROL_START,
		SPDIF_BASE + SPDIF_REG_CONFIG_CONTROL);
	write32(1, SPDIF_BASE + SPDIF_REG_OUTPUT_ENABLE);
	dsb();
}

void spdif_stop(void)
{
	pervasive_spdif_reset_enable();
	pervasive_spdif_clock_disable();
}

struct dmac_device spdif_get_dmac_device(void)
{
	return (struct dmac_device){
		.address = (uint32_t)(SPDIF_BASE + SPDIF_REG_DATA),
		.request = DMAC4_REQUEST_SPDIF,
		.block_size = SPDIF_BLOCK_SIZE,
	};
}
