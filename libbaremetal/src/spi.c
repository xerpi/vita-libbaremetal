#include "spi.h"
#include "pervasive.h"
#include "timer.h"
#include "utils.h"

int spi_init(enum spi_bus bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	pervasive_clock_enable_spi(bus);
	pervasive_reset_exit_spi(bus);

	if (bus == 2) {
		spi_reg_write(spi_regs, SPI_REG_CONTROL, 0x30001);
		spi_reg_write(spi_regs, SPI_REG_DMA_CONTROL, 0xF);
		spi_reg_write(spi_regs, SPI_REG_INT_CONTROL, 3);
	}

	spi_reg_write(spi_regs, SPI_REG_MODE, 0);
	spi_reg_read(spi_regs, SPI_REG_MODE);

	dsb();

	return 0;
}

/*
 * Send size bytes, padding the last word with zero. The transfer starts once
 * all the words are in the TX FIFO.
 */
void spi_write(enum spi_bus bus, const void *buffer, size_t size)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);
	const uint8_t *data = buffer;
	size_t i;

	/* Drop what is left from the previous transfer */
	while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL))
		spi_reg_read(spi_regs, SPI_REG_RX_FIFO);

	spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL);
	spi_reg_write(spi_regs, SPI_REG_INT_STATUS, SPI_INT_STATUS_TRANSFER);

	for (i = 0; i < size; i += 2) {
		uint32_t word = data[i];

		if (i + 1 < size)
			word |= (uint32_t)data[i + 1] << 8;

		spi_reg_write(spi_regs, SPI_REG_TX_FIFO, word);
	}

	spi_reg_write(spi_regs, SPI_REG_CONTROL, 0);
	spi_reg_write(spi_regs, SPI_REG_START, 1);
	spi_reg_read(spi_regs, SPI_REG_START);
	dsb();
}

/*
 * Empty the RX FIFO into buffer and end the transfer. Returns how many bytes
 * were received, which can be more than size: the rest is dropped.
 */
size_t spi_read(enum spi_bus bus, void *buffer, size_t size)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);
	uint8_t *data = buffer;
	size_t i = 0;

	while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL)) {
		uint32_t word = spi_reg_read(spi_regs, SPI_REG_RX_FIFO);

		if (i < size)
			data[i] = word & 0xFF;
		if (i + 1 < size)
			data[i + 1] = (word >> 8) & 0xFF;
		i += 2;
	}

	spi_reg_write(spi_regs, SPI_REG_START, 0);
	spi_reg_read(spi_regs, SPI_REG_START);
	dsb();

	return i;
}

/* The CONTROL value for DBI transfers */
#define SPI_DBI_CONTROL 0x30001

/*
 * The controller shifts LSB first, so each byte is bit reversed to go out
 * MSB first after the D/CX bit.
 */
#define SPI_DBI_DCX_DATA 1

/*
 * Append a 9 bit word to the bit buffer and push every complete 16 bit
 * half word to the TX FIFO.
 */
static inline void spi_dbi_push_word(volatile uint32_t *spi_regs,
				     uint32_t *tmpbuff, uint32_t *tmpbuff_size,
				     uint32_t word)
{
	*tmpbuff |= word << *tmpbuff_size;
	*tmpbuff_size += 9;

	while (*tmpbuff_size > 15) {
		POLL_UNTIL(spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL) !=
				   SPI_TX_FIFO_FULL,
			   POLL_TRIES);

		spi_reg_write(spi_regs, SPI_REG_TX_FIFO, *tmpbuff);

		*tmpbuff >>= 16;
		*tmpbuff_size -= 16;
	}
}

/*
 * The RX FIFO keeps what the panel sent back during the transfer, for
 * spi_dbi_read().
 */
int spi_dbi_write(enum spi_bus bus, const struct spi_dbi_cmd *cmd)
{
	uint32_t i;
	bool done;
	volatile uint32_t *spi_regs = SPI_REGS(bus);
	uint32_t tmpbuff = 0;
	uint32_t tmpbuff_size = 0;

	pervasive_clock_enable_spi(bus);

	while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL))
		spi_reg_read(spi_regs, SPI_REG_RX_FIFO);

	spi_reg_write(spi_regs, SPI_REG_CONTROL, SPI_DBI_CONTROL);
	spi_reg_write(spi_regs, SPI_REG_START, 1);

	spi_dbi_push_word(spi_regs, &tmpbuff, &tmpbuff_size,
			  bitrev8(cmd->cmd) << 1);

	for (i = 0; i < cmd->size; i++) {
		spi_dbi_push_word(spi_regs, &tmpbuff, &tmpbuff_size,
				  (bitrev8(cmd->data[i]) << 1) |
					  SPI_DBI_DCX_DATA);
	}

	/* Pad with zero words until the bit buffer is flushed */
	while (tmpbuff_size > 0)
		spi_dbi_push_word(spi_regs, &tmpbuff, &tmpbuff_size, 0);

	spi_reg_write(spi_regs, SPI_REG_START, 1);

	done = POLL_UNTIL(!spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL),
			  POLL_TRIES);

	spi_reg_write(spi_regs, SPI_REG_START, 0);

	done &= POLL_UNTIL(!(spi_reg_read(spi_regs, SPI_REG_START) & 1),
			   POLL_TRIES);
	dsb();

	pervasive_clock_disable_spi(bus);

	return done ? 0 : -1;
}

/*
 * Read the bytes the panel sent during the last spi_dbi_write(), skipping
 * the first dummy_bits bits.
 */
int spi_dbi_read(enum spi_bus bus, uint8_t *buffer, uint32_t size,
		 uint32_t dummy_bits)
{
	int ret = 0;
	volatile uint32_t *spi_regs = SPI_REGS(bus);
	uint32_t readcnt = 0;
	uint32_t tmp_bits = 0;
	uint32_t tmp = 0;

	pervasive_clock_enable_spi(bus);

	while (readcnt < size) {
		if (!POLL_UNTIL(spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL),
				POLL_TRIES)) {
			ret = -1;
			break;
		}

		tmp = tmp |
		      (spi_reg_read(spi_regs, SPI_REG_RX_FIFO) << tmp_bits);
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

	pervasive_clock_disable_spi(bus);

	return ret;
}

/* One display frame, the unit of the command list delay entries */
#define SPI_DBI_FRAME_US 16000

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
			if (spi_dbi_write(bus, cmd) < 0)
				return -1;
			cmd = (const struct spi_dbi_cmd *)&cmd->data[cmd->size];
		}
	}

	return 0;
}
