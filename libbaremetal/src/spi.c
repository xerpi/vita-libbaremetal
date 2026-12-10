/* SPDX-License-Identifier: MIT */
#include "spi.h"
#include "pervasive.h"
#include "utils.h"

int spi_init(enum spi_bus bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	pervasive_clock_enable_spi(bus);
	pervasive_reset_exit_spi(bus);

	if (bus == SPI_BUS_OLED_LCD) {
		spi_reg_write(spi_regs, SPI_REG_CONTROL, SPI_CONTROL_DBI);
		spi_reg_write(spi_regs, SPI_REG_DMA_CONTROL, 0xF);
		spi_reg_write(spi_regs, SPI_REG_INT_CONTROL, 3);
	}

	spi_reg_write(spi_regs, SPI_REG_MODE, 0);
	spi_reg_read(spi_regs, SPI_REG_MODE);

	dsb();

	return 0;
}

/* Drop what is left in the RX FIFO from the previous transfer */
void spi_rx_drain(enum spi_bus bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL))
		spi_reg_read(spi_regs, SPI_REG_RX_FIFO);
}

bool spi_rx_pending(enum spi_bus bus)
{
	return spi_reg_read(SPI_REGS(bus), SPI_REG_RX_FIFO_LEVEL) != 0;
}

/* Wait for a word in the RX FIFO and take it */
bool spi_rx_pop(enum spi_bus bus, uint32_t *word)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	if (!POLL_UNTIL(spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL),
			POLL_TRIES))
		return false;

	*word = spi_reg_read(spi_regs, SPI_REG_RX_FIFO);
	return true;
}

/* Wait for room in the TX FIFO and add a word */
bool spi_tx_push(enum spi_bus bus, uint32_t word)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);
	bool room;

	room = POLL_UNTIL(spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL) !=
				  SPI_TX_FIFO_FULL,
			  POLL_TRIES);

	spi_reg_write(spi_regs, SPI_REG_TX_FIFO, word);
	return room;
}

void spi_transfer_start(enum spi_bus bus, uint32_t control)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	spi_reg_write(spi_regs, SPI_REG_CONTROL, control);
	spi_reg_write(spi_regs, SPI_REG_START, 1);
}

/* Kick the transfer again and wait until the TX FIFO is empty */
bool spi_transfer_flush(enum spi_bus bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	spi_reg_write(spi_regs, SPI_REG_START, 1);

	return POLL_UNTIL(!spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL),
			  POLL_TRIES);
}

bool spi_transfer_stop(enum spi_bus bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);
	bool stopped;

	spi_reg_write(spi_regs, SPI_REG_START, 0);
	stopped = POLL_UNTIL(!(spi_reg_read(spi_regs, SPI_REG_START) & 1),
			     POLL_TRIES);
	dsb();

	return stopped;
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

	spi_rx_drain(bus);

	spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL);
	spi_reg_write(spi_regs, SPI_REG_INT_STATUS, SPI_INT_STATUS_TRANSFER);

	for (i = 0; i < size; i += 2) {
		uint32_t word = data[i];

		if (i + 1 < size)
			word |= (uint32_t)data[i + 1] << 8;

		spi_tx_push(bus, word);
	}

	spi_transfer_start(bus, SPI_CONTROL_PLAIN);
	spi_reg_read(spi_regs, SPI_REG_START);
	dsb();
}

/*
 * Empty the RX FIFO into buffer and end the transfer. Returns how many bytes
 * were received, which can be more than size: the rest is dropped.
 */
size_t spi_read(enum spi_bus bus, void *buffer, size_t size)
{
	uint8_t *data = buffer;
	uint32_t word;
	size_t i = 0;

	while (spi_rx_pending(bus) && spi_rx_pop(bus, &word)) {
		if (i < size)
			data[i] = word & 0xFF;
		if (i + 1 < size)
			data[i + 1] = (word >> 8) & 0xFF;
		i += 2;
	}

	spi_transfer_stop(bus);

	return i;
}
