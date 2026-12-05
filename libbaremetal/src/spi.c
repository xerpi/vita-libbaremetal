#include "spi.h"
#include "pervasive.h"
#include "utils.h"

int spi_init(int bus)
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

void spi_write_start(int bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	/*
	 * Flush pending data to be read from the FIFO
	 */
	while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL))
		spi_reg_read(spi_regs, SPI_REG_RX_FIFO);

	spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL);
	spi_reg_write(spi_regs, SPI_REG_INT_STATUS, 0x600);
}

void spi_write_end(int bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	spi_reg_write(spi_regs, SPI_REG_CONTROL, 0);
	spi_reg_write(spi_regs, SPI_REG_START, 1);
	spi_reg_read(spi_regs, SPI_REG_START);
	dsb();
}

void spi_write(int bus, uint32_t data)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	spi_reg_write(spi_regs, SPI_REG_TX_FIFO, data);
}

int spi_read_available(int bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	return spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL);
}

int spi_read(int bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	return spi_reg_read(spi_regs, SPI_REG_RX_FIFO);
}

void spi_read_end(int bus)
{
	volatile uint32_t *spi_regs = SPI_REGS(bus);

	spi_reg_write(spi_regs, SPI_REG_START, 0);
	spi_reg_read(spi_regs, SPI_REG_START);
	dsb();
}
