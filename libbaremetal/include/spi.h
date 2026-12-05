#ifndef SPI_H
#define SPI_H

#include <stdint.h>

#define SPI_BASE_ADDR 0xE0A00000
#define SPI_REGS(bus) ((volatile uint32_t *)(SPI_BASE_ADDR + (bus) * 0x10000))

#define SPI_REG_RX_FIFO	      0x00
#define SPI_REG_TX_FIFO	      0x04
#define SPI_REG_CONTROL	      0x08
#define SPI_REG_INT_CONTROL   0x0C
#define SPI_REG_START	      0x10 /* Write 1 to start a transfer */
#define SPI_REG_DMA_CONTROL   0x14
#define SPI_REG_MODE	      0x20
#define SPI_REG_INT_STATUS    0x24 /* Write 1 to clear */
#define SPI_REG_RX_FIFO_LEVEL 0x28
#define SPI_REG_TX_FIFO_LEVEL 0x2C
#define SPI_TX_FIFO_FULL      0x7F

static inline uint32_t spi_reg_read(volatile uint32_t *regs, uint32_t reg)
{
	return regs[reg / 4];
}

static inline void spi_reg_write(volatile uint32_t *regs, uint32_t reg,
				 uint32_t val)
{
	regs[reg / 4] = val;
}

int spi_init(int bus);
void spi_write_start(int bus);
void spi_write_end(int bus);
void spi_write(int bus, uint32_t data);
int spi_read_available(int bus);
int spi_read(int bus);
void spi_read_end(int bus);

#endif
