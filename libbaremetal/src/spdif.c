/* SPDX-License-Identifier: MIT */
#include "spdif.h"
#include "pervasive.h"
#include "timer.h"
#include "utils.h"

/*
 * The S/PDIF output, for the sound of the HDMI chip. Gate and reset are
 * PERVASIVE_DEV_SPDIF. The clock is the audio clock of the clock generator, 24.576 or
 * 22.5792 MHz, half of it with PERVASIVE_BASECLK_AUDIO_HALF. The sample rate is that
 * clock / 128 / CLOCK_DIVIDER / RATE_DIVIDER.
 *
 * The buffer holds 1024 frames in 16 blocks of 64, the DMA controller fills half of it.
 * Sending starts with the first full block and then goes on also without new samples.
 * Before that the receiver sees half of the rate. A block more than fits and only one
 * block is sent.
 *
 * 192 frames are a block of the standard (IEC 60958), with a channel status of 192 bits.
 */
#define SPDIF_BASE ((void *)0xE04D0000)

#define SPDIF_REG_CONTROL	   0x0000 /* Bit 0 can be written, no effect */
#define SPDIF_REG_BLOCKS	   0x0004 /* Read only */
#define SPDIF_REG_REQUEST_SIZE	   0x0010
#define SPDIF_REG_INTERRUPT_ENABLE 0x0014 /* SPDIF_EVENT_* */
#define SPDIF_REG_INTERRUPT	   0x0018 /* SPDIF_EVENT_*, write 1 to clear */
#define SPDIF_REG_OUTPUT_ENABLE	   0x001C /* Bit 0 */
#define SPDIF_REG_REQUESTS	   0x0020 /* Read only */
/*
 * No effect on the samples, the rate, the channel status and the requests, also not when
 * they are written before the start: bits 10:8, 6:4 and 2:0 of 0x24, the same in both
 * halves of 0x28, bits 22:16, 14:8 and 6:0 of 0x2C, 0x30 and 0x34
 */
#define SPDIF_REG_UNK_24	   0x0024
#define SPDIF_REG_UNK_28	   0x0028
#define SPDIF_REG_UNK_2C	   0x002C
#define SPDIF_REG_UNK_30	   0x0030
#define SPDIF_REG_UNK_34	   0x0034
#define SPDIF_REG_TRANSMIT_CONTROL 0x2000
/* Bits 0xF1F00D00, 0x00100C00 after a reset. No effect either */
#define SPDIF_REG_UNK_2004	   0x2004
#define SPDIF_REG_UNK_3000	   0x3000 /* Bit 0 can be written, no effect */
#define SPDIF_REG_CONFIG_CONTROL   0x3200
#define SPDIF_REG_CONFIG(n)	   (0x3204 + 4 * (n)) /* 18 words, see below */
#define SPDIF_REG_UNK_324C	   0x324C /* Bit 0 can be written, no effect */
#define SPDIF_REG_DATA		   0x8000

/* Both count modulo 8 */
#define SPDIF_BLOCKS_WRITTEN_MASK GENMASK(2, 0)
#define SPDIF_BLOCKS_SENT_MASK	  GENMASK(6, 4)

/*
 * Frames for each request of the DMA controller. Its block has to be the same size, else it
 * stops after the first ones.
 */
#define SPDIF_REQUEST_SIZE_MASK GENMASK(1, 0)
#define SPDIF_REQUEST_SIZE_64	0
#define SPDIF_REQUEST_SIZE_128	1
#define SPDIF_REQUEST_SIZE_256	2
#define SPDIF_REQUEST_SIZE_NONE 3 /* No requests */

/* Interrupt 246 for the ones in INTERRUPT_ENABLE */
#define SPDIF_EVENT_EMPTY   BIT(7)  /* The last block is sent */
#define SPDIF_EVENT_CONFIG  BIT(11) /* The banks of CONFIG were changed */
#define SPDIF_EVENT_REQUEST BIT(23) /* The frames of one request are sent */

#define SPDIF_REQUESTS_ACTIVE	    BIT(0)
#define SPDIF_REQUESTS_WAITING_MASK GENMASK(7, 4) /* After the active one */

/* The receiver finds no rate with the values from 4 on */
#define SPDIF_TRANSMIT_RATE_DIVIDER_MASK GENMASK(23, 20)
#define SPDIF_TRANSMIT_RATE_DIVIDER_1	 0
#define SPDIF_TRANSMIT_RATE_DIVIDER_2	 1
#define SPDIF_TRANSMIT_RATE_DIVIDER_4	 2
#define SPDIF_TRANSMIT_RATE_DIVIDER_6	 3

/* CONFIG_CONTROL, 0x00110000 after a reset. It is written with 1 before a new setup */
#define SPDIF_CONFIG_CONTROL_SETUP		 BIT(0)	       /* Reads 0 */
#define SPDIF_CONFIG_CONTROL_UNK_7_5_MASK	 GENMASK(7, 5) /* No effect */
/*
 * With 16 bits a word is one frame, the left channel in bits 15:0 and the right one in
 * 31:16. The others take a word for each channel, left first.
 */
#define SPDIF_CONFIG_CONTROL_SAMPLE_BITS_MASK	 GENMASK(9, 8)
#define SPDIF_CONFIG_CONTROL_SAMPLE_BITS_16	 0
#define SPDIF_CONFIG_CONTROL_SAMPLE_BITS_24	 1 /* 3 is the same */
#define SPDIF_CONFIG_CONTROL_SAMPLE_BITS_20	 2
/* The sample is in the high bits of its word and not in the low ones. Not with 16 bits */
#define SPDIF_CONFIG_CONTROL_LEFT_JUSTIFIED	 BIT(11)
/*
 * Words with 24 bits of sample in 23:0 and the other bits of a subframe behind it, the
 * channel status is bit 26. CONFIG is not used then, and the two fields above neither.
 */
#define SPDIF_CONFIG_CONTROL_SUBFRAMES		 BIT(12)
#define SPDIF_CONFIG_CONTROL_CLOCK_DIVIDER_MASK	 GENMASK(23, 20) /* 0 is 1 */
#define SPDIF_CONFIG_CONTROL_CLOCK_DIVIDER_48000 4
#define SPDIF_CONFIG_CONTROL_UNK_25		 BIT(25) /* No effect */
#define SPDIF_CONFIG_CONTROL_UNK_26		 BIT(26) /* No effect */
#define SPDIF_CONFIG_CONTROL_START		 BIT(31)

/*
 * CONFIG: three times 192 bits, one for each frame of a block, the first in bit 31. The last
 * group is the channel status, the others are likely the validity and the user bits.
 *
 * There are two banks which take turns, one for each block. Before the start the first write
 * of a word goes to one and the second to the other. After it the words are the ones of the
 * bank that is not sent.
 */
#define SPDIF_CONFIG_COUNT	    18
#define SPDIF_CONFIG_BANKS	    2
#define SPDIF_CONFIG_CHANNEL_STATUS 12 /* The first word of it */

/* Bits 0 to 31 of the channel status. The other bits are 0, so PCM for home devices */
#define SPDIF_CHANNEL_STATUS_CATEGORY_MASK GENMASK(23, 16)
#define SPDIF_CHANNEL_STATUS_RATE_MASK	   GENMASK(7, 4)
#define SPDIF_CHANNEL_STATUS_RATE_44100	   0x0
#define SPDIF_CHANNEL_STATUS_RATE_48000	   0x4
#define SPDIF_CHANNEL_STATUS_RATE_32000	   0xC

#define SPDIF_CATEGORY_DEFAULT 0x1F

#define SPDIF_RESET_US 5

/* 64 frames */
#define SPDIF_BLOCK_SIZE 256

static void spdif_write_config(void)
{
	const uint32_t channel_status =
		FIELD_PREP(SPDIF_CHANNEL_STATUS_CATEGORY_MASK,
			   SPDIF_CATEGORY_DEFAULT) |
		FIELD_PREP(SPDIF_CHANNEL_STATUS_RATE_MASK,
			   SPDIF_CHANNEL_STATUS_RATE_48000);

	for (int bank = 0; bank < SPDIF_CONFIG_BANKS; bank++) {
		for (int i = 0; i < SPDIF_CONFIG_COUNT; i++) {
			write32(i == SPDIF_CONFIG_CHANNEL_STATUS
					? channel_status
					: 0,
				SPDIF_BASE + SPDIF_REG_CONFIG(i));
		}
	}
}

void spdif_start(void)
{
	const uint32_t control =
		FIELD_PREP(SPDIF_CONFIG_CONTROL_SAMPLE_BITS_MASK,
			   SPDIF_CONFIG_CONTROL_SAMPLE_BITS_16) |
		FIELD_PREP(SPDIF_CONFIG_CONTROL_CLOCK_DIVIDER_MASK,
			   SPDIF_CONFIG_CONTROL_CLOCK_DIVIDER_48000);

	pervasive_spdif_clock_enable();
	pervasive_spdif_reset_enable();
	udelay(SPDIF_RESET_US);
	pervasive_spdif_reset_disable();

	write32(SPDIF_CONFIG_CONTROL_SETUP,
		SPDIF_BASE + SPDIF_REG_CONFIG_CONTROL);
	write32(FIELD_PREP(SPDIF_TRANSMIT_RATE_DIVIDER_MASK,
			   SPDIF_TRANSMIT_RATE_DIVIDER_1),
		SPDIF_BASE + SPDIF_REG_TRANSMIT_CONTROL);
	write32(FIELD_PREP(SPDIF_REQUEST_SIZE_MASK, SPDIF_REQUEST_SIZE_64),
		SPDIF_BASE + SPDIF_REG_REQUEST_SIZE);
	spdif_write_config();
	write32(control, SPDIF_BASE + SPDIF_REG_CONFIG_CONTROL);
	write32(control | SPDIF_CONFIG_CONTROL_START,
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
