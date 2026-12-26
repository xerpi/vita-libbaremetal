/* SPDX-License-Identifier: MIT */
#include "i2s.h"
#include "pervasive.h"
#include "timer.h"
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
 * A word of DATA is one frame, the left channel in bits 15:0 and the right one in 31:16.
 *
 * The buffer holds 64 words in two halves of 32. An output sends whole halves only: 33
 * to 63 words send the first 32.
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
#define I2S_REG_STARTED		0x0C /* Read only, the start bits of CONTROL */
#define I2S_REG_FORMAT		0x10
#define I2S_REG_STATUS		0x14
#define I2S_REG_INTERRUPT_MASK	0x18
#define I2S_REG_STATUS_CLEAR	0x1C /* Write 1 to clear bits of STATUS */
#define I2S_REG_TRANSFER_MODE	0x20
#define I2S_REG_TRANSFER_ENABLE 0x24
#define I2S_REG_ERROR_POSITION	0x28 /* Read only, see below */
/* Read only, always 0 so far. Also 0xDC and 0xF4 */
#define I2S_REG_UNK_D8		0xD8
/*
 * 0xE0 to 0xF0 change neither the rate, the samples nor another word, before the start or
 * after it. Bits 9:0 can be written
 */
#define I2S_REG_UNK_E0		0xE0
#define I2S_REG_UNK_E4		0xE4 /* Bits 19:0 */
#define I2S_REG_UNK_E8		0xE8 /* Bits 25:16 and 9:0 */
#define I2S_REG_UNK_EC		0xEC /* Bits 19:0 */
#define I2S_REG_UNK_F0		0xF0 /* Bits 15:0 */
#define I2S_REG_FRAME_MODE	0xF8
#define I2S_REG_DATA		0x100

/*
 * Both are written once, in any order, and stay until a reset of the port. A port that
 * gives the clock only needs START_CLOCK, one that moves data needs both.
 */
#define I2S_CONTROL_START_DATA	BIT(0)
#define I2S_CONTROL_START_CLOCK BIT(8)

/*
 * STATE has the start bits too. RUNNING: both are set, TRANSFER_ENABLE is on and there is
 * a clock.
 */
#define I2S_STATE_RUNNING BIT(1)

/*
 * Bits of a sample, 1 to 15. 0 and 16 to 31 are 16 bits. A shorter sample is in the high
 * bits of its 16, an input reads 0 below it and an output sends 0 there. The frame keeps
 * its 32 bit clocks. No effect on a port that gives the clock.
 */
#define I2S_FORMAT_SAMPLE_BITS_MASK   GENMASK(4, 0)
/* A word is one sample of one channel, in bits 31:16. Not on port 3 */
#define I2S_FORMAT_WORD_PER_CHANNEL   BIT(5)
/* No frames then, on the port itself or on the one that gives its clock */
#define I2S_FORMAT_NO_CLOCK	      BIT(8)
/*
 * 1: I2S, a sample starts one bit clock after the edge of the word clock. 0: left
 * justified, it starts with the edge. The port that gives the clock needs the same value
 */
#define I2S_FORMAT_DATA_DELAY	      BIT(11)
/* Audio clocks for one frame. Only the one of the port that gives the clock counts */
#define I2S_FORMAT_CLOCK_DIVIDER_MASK GENMASK(13, 12)
#define I2S_FORMAT_CLOCK_DIVIDER_256  0
#define I2S_FORMAT_CLOCK_DIVIDER_384  1
#define I2S_FORMAT_CLOCK_DIVIDER_512  2 /* 48 or 44.1 kHz */
#define I2S_FORMAT_CLOCK_DIVIDER_1024 3
#define I2S_FORMAT_UNK_16	      BIT(16) /* No effect on the samples */
#define I2S_FORMAT_DEFAULT                          \
	(FIELD_PREP(I2S_FORMAT_CLOCK_DIVIDER_MASK,  \
		    I2S_FORMAT_CLOCK_DIVIDER_512) | \
	 I2S_FORMAT_DATA_DELAY | FIELD_PREP(I2S_FORMAT_SAMPLE_BITS_MASK, 16))

/*
 * The bits stay until 1 is written to them in STATUS_CLEAR. Reading or writing data does not
 * clear them. READY comes back at once while another half is waiting. The DMA controller
 * clears READY by itself with TRANSFER_MODE_DMA.
 */
/* Input: 32 words came. Output: 32 words fit, already 1 before the start */
#define I2S_STATUS_READY    BIT(0)
/* Input: 65 words came and none was read. Output: a word more than fits */
#define I2S_STATUS_OVERFLOW BIT(1)
/*
 * Output: the last whole half is sent, again every 32 words while nothing new comes. Only
 * after a first half. Input: more words were read than came
 */
#define I2S_STATUS_EMPTY    BIT(2)

/*
 * 1 keeps a bit of STATUS away from the interrupt line. 7 after a reset. Interrupt 192 is
 * port 7, 193 port 0, 194 port 1, 195 port 4, 196 port 2. The clock ports 3 and 5 have none.
 */
#define I2S_INTERRUPT_MASK_STATUS_MASK GENMASK(2, 0)
/* 1 keeps READY away from the DMA controller, a transfer then waits forever */
#define I2S_INTERRUPT_MASK_DMA_REQUEST BIT(16)

#define I2S_TRANSFER_MODE_UNK_0 BIT(0) /* No effect */
/*
 * Ask the DMA controller for every half of the buffer, 128 bytes, on inputs and outputs.
 * With 0 the next one is only asked for when READY is cleared. The requests are
 * DMAC4_REQUEST_* in dmac_regs.h.
 */
#define I2S_TRANSFER_MODE_DMA	BIT(1)

/*
 * ERROR_POSITION: the byte in the buffer where the port was at the first OVERFLOW or EMPTY
 * since the flag was cleared, 0 before that.
 */

/* Only read when the port starts. Of no use on the port that gives the clock */
#define I2S_FRAME_MODE_SWAP_CHANNELS BIT(0)
/* The data are one bit clock earlier on an output and later on an input */
#define I2S_FRAME_MODE_SHIFT_BIT     BIT(1)
/*
 * One sample per frame, all on one channel. A word has the samples of two frames, the high
 * half first, and an output is silent on the other channel.
 */
#define I2S_FRAME_MODE_MONO	     BIT(2)

/* 0: the buffer is used as always, but an input reads zeros and an output is silent */
#define I2S_TRANSFER_ENABLE_DATA BIT(0)

#define I2S_RESET_US 5

/* Half of the buffer, what a port asks for */
#define I2S_BLOCK_SIZE 128

struct i2s_port_info {
	void *base;
	uint32_t request; /* DMAC4_REQUEST_*, 0 for a clock port */
};

static const struct i2s_port_info i2s_ports[] = {
	[I2S_PORT_0] = { I2S0_BASE, DMAC4_REQUEST_I2S0 },
	[I2S_PORT_1] = { I2S1_BASE, DMAC4_REQUEST_I2S1 },
	[I2S_PORT_2] = { I2S2_BASE, DMAC4_REQUEST_I2S2 },
	[I2S_PORT_3] = { I2S3_BASE },
	[I2S_PORT_4] = { I2S4_BASE, DMAC4_REQUEST_I2S4 },
	[I2S_PORT_5] = { I2S5_BASE },
	[I2S_PORT_7] = { I2S7_BASE, DMAC4_REQUEST_I2S7 },
};

void i2s_start(enum i2s_port port)
{
	const struct i2s_port_info *const info = &i2s_ports[port];

	pervasive_i2s_clock_enable(port);
	pervasive_i2s_reset_enable(port);
	udelay(I2S_RESET_US);
	pervasive_i2s_reset_disable(port);

	write32(I2S_FORMAT_DEFAULT, info->base + I2S_REG_FORMAT);
	write32(0, info->base + I2S_REG_FRAME_MODE);
	write32(I2S_CONTROL_START_CLOCK, info->base + I2S_REG_CONTROL);
	if (info->request) {
		write32(I2S_STATUS_READY, info->base + I2S_REG_INTERRUPT_MASK);
		write32(I2S_TRANSFER_ENABLE_DATA,
			info->base + I2S_REG_TRANSFER_ENABLE);
		write32(I2S_TRANSFER_MODE_DMA,
			info->base + I2S_REG_TRANSFER_MODE);
		write32(I2S_CONTROL_START_DATA, info->base + I2S_REG_CONTROL);
	}
	dsb();
}

void i2s_stop(enum i2s_port port)
{
	pervasive_i2s_reset_enable(port);
	pervasive_i2s_clock_disable(port);
}

struct dmac_device i2s_get_dmac_device(enum i2s_port port)
{
	return (struct dmac_device){
		.address = (uint32_t)(i2s_ports[port].base + I2S_REG_DATA),
		.request = i2s_ports[port].request,
		.block_size = I2S_BLOCK_SIZE,
	};
}
