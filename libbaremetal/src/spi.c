#include "spi.h"
#include "pervasive.h"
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
