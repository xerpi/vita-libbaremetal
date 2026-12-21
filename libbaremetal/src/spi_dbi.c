/* SPDX-License-Identifier: MIT */
#include "spi_dbi.h"
#include "pervasive.h"
#include "timer.h"
#include "utils.h"

/*
 * The controller shifts LSB first, so each byte is bit reversed to go out
 * MSB first after the D/CX bit.
 */
#define SPI_DBI_DCX_DATA 1

/* The D/CX bit and the 8 bits of a command or parameter */
#define SPI_DBI_WORD_BITS 9
#define SPI_DBI_SLOT_MASK 0x1FF

/* The command word and the empty slot after it */
#define SPI_DBI_READ_SKIP_SLOTS 2

/* One display frame, the unit of the command list delay entries */
#define SPI_DBI_FRAME_US 16000

/* One command list entry */
struct spi_dbi_cmd {
	uint8_t cmd;
	uint8_t size;
	uint8_t data[];
};

/* Parameter slots for the reads, one more than the longest reply */
static const uint8_t spi_dbi_zeros[SPI_DBI_READ_MAX + 1];

/*
 * Append a 9 bit word to the bit buffer and push every complete 16 bit
 * half word to the TX FIFO.
 */
static inline bool spi_dbi_push_word(enum spi_bus bus, uint32_t *tmpbuff,
				     uint32_t *tmpbuff_size, uint32_t word)
{
	bool ok = true;

	*tmpbuff |= word << *tmpbuff_size;
	*tmpbuff_size += SPI_DBI_WORD_BITS;

	while (*tmpbuff_size > 15) {
		ok &= spi_tx_push(bus, *tmpbuff);
		*tmpbuff >>= 16;
		*tmpbuff_size -= 16;
	}

	return ok;
}

/*
 * Send a command and its parameters in one transfer. The RX FIFO keeps what
 * the panel sent back meanwhile, for spi_dbi_read().
 */
static int spi_dbi_send(enum spi_bus bus, uint8_t cmd, const uint8_t *data,
			size_t size)
{
	uint32_t tmpbuff = 0;
	uint32_t tmpbuff_size = 0;
	size_t i;
	bool done;

	pervasive_spi_clock_enable(bus);

	spi_rx_drain(bus);
	spi_transfer_start(bus, SPI_CONTROL_DBI);

	done = spi_dbi_push_word(bus, &tmpbuff, &tmpbuff_size,
				 bitrev8(cmd) << 1);

	for (i = 0; i < size; i++) {
		done &= spi_dbi_push_word(bus, &tmpbuff, &tmpbuff_size,
					  (bitrev8(data[i]) << 1) |
						  SPI_DBI_DCX_DATA);
	}

	/* Pad with zero words until the bit buffer is flushed */
	while (tmpbuff_size > 0)
		done &= spi_dbi_push_word(bus, &tmpbuff, &tmpbuff_size, 0);

	done &= spi_transfer_flush(bus);
	done &= spi_transfer_stop(bus);

	pervasive_spi_clock_disable(bus);

	return done ? 0 : -1;
}

/*
 * Read the bytes the panel sent during the last spi_dbi_write(), skipping
 * the first dummy_bits bits.
 */
static int spi_dbi_read(enum spi_bus bus, uint8_t *buffer, size_t size,
			uint32_t dummy_bits)
{
	int ret = 0;
	size_t readcnt = 0;
	uint32_t tmp_bits = 0;
	uint32_t tmp = 0;
	uint32_t word;

	pervasive_spi_clock_enable(bus);

	while (readcnt < size) {
		if (!spi_rx_pop(bus, &word)) {
			ret = -1;
			break;
		}

		tmp = tmp | (word << tmp_bits);
		tmp_bits = tmp_bits + 16;

		if (dummy_bits != 0) {
			tmp_bits = tmp_bits - dummy_bits;
			tmp = tmp >> dummy_bits;
			dummy_bits = 0;
			if (tmp_bits == 7)
				continue;
		}

		while (tmp_bits >= 8) {
			buffer[readcnt++] = bitrev8(tmp & 0xFF);
			tmp = tmp >> 8;
			tmp_bits -= 8;
		}
	}

	pervasive_spi_clock_disable(bus);

	return ret;
}

int spi_dbi_command_buf(enum spi_bus bus, uint8_t cmd, const uint8_t *data,
			size_t size)
{
	return spi_dbi_send(bus, cmd, data, size);
}

/*
 * The reply comes in while the parameter slots go out, so send one zero
 * parameter per byte to read, and skip the bits of the command word.
 */
int spi_dbi_command_read(enum spi_bus bus, uint8_t cmd, uint8_t *buffer,
			 size_t size)
{
	if (size > SPI_DBI_READ_MAX)
		return -1;

	if (spi_dbi_send(bus, cmd, spi_dbi_zeros, size) < 0)
		return -1;

	return spi_dbi_read(bus, buffer, size, SPI_DBI_WORD_BITS);
}

/*
 * Read the bytes the panel sent during the last spi_dbi_send(), one byte in
 * each 9 bit slot after its first bit, skipping the first skip_slots slots.
 */
static int spi_dbi_read_slots(enum spi_bus bus, uint8_t *buffer, size_t size,
			      uint32_t skip_slots)
{
	int ret = 0;
	size_t readcnt = 0;
	uint32_t tmp_bits = 0;
	uint32_t tmp = 0;
	uint32_t word;

	pervasive_spi_clock_enable(bus);

	while (readcnt < size) {
		if (!spi_rx_pop(bus, &word)) {
			ret = -1;
			break;
		}

		tmp |= word << tmp_bits;
		tmp_bits += 16;

		while (tmp_bits >= SPI_DBI_WORD_BITS && readcnt < size) {
			const uint32_t slot = tmp & SPI_DBI_SLOT_MASK;

			tmp >>= SPI_DBI_WORD_BITS;
			tmp_bits -= SPI_DBI_WORD_BITS;
			if (skip_slots)
				skip_slots--;
			else
				buffer[readcnt++] = bitrev8(slot >> 1);
		}
	}

	pervasive_spi_clock_disable(bus);

	return ret;
}

/*
 * The same with one more parameter slot. The slot after the command word
 * carries no data.
 */
int spi_dbi_command_read_slots(enum spi_bus bus, uint8_t cmd, uint8_t *buffer,
			       size_t size)
{
	if (size > SPI_DBI_READ_MAX)
		return -1;

	if (spi_dbi_send(bus, cmd, spi_dbi_zeros, size + 1) < 0)
		return -1;

	return spi_dbi_read_slots(bus, buffer, size, SPI_DBI_READ_SKIP_SLOTS);
}

int spi_dbi_write_cmdlist(enum spi_bus bus, const uint8_t *cmdlist)
{
	const struct spi_dbi_cmd *cmd = (const struct spi_dbi_cmd *)cmdlist;
	uint32_t frames;

	/* Commands go out back to back, a delay entry waits size frames */
	while (cmd->cmd != SPI_DBI_CMD_END) {
		if (cmd->cmd == SPI_DBI_CMD_DELAY) {
			for (frames = cmd->size; frames > 0; frames--)
				udelay(SPI_DBI_FRAME_US);
			cmd++;
		} else {
			if (spi_dbi_send(bus, cmd->cmd, cmd->data, cmd->size) <
			    0) {
				return -1;
			}
			cmd = (const struct spi_dbi_cmd *)&cmd->data[cmd->size];
		}
	}

	return 0;
}
