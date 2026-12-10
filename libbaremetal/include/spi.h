/* SPDX-License-Identifier: MIT */
#ifndef SPI_H
#define SPI_H

#include <stddef.h>
#include <stdint.h>

enum spi_bus {
	SPI_BUS_0 = 0,
	SPI_BUS_2 = 2,
	SPI_BUS_SYSCON = SPI_BUS_0,
	SPI_BUS_OLED_LCD = SPI_BUS_2,
};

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

#define SPI_INT_STATUS_TRANSFER (BIT(9) | BIT(10))

/* CONTROL values: plain transfers, and the panel bus (MIPI DBI) */
#define SPI_CONTROL_PLAIN 0
#define SPI_CONTROL_DBI	  0x30001

static inline uint32_t spi_reg_read(volatile uint32_t *regs, uint32_t reg)
{
	return regs[reg / 4];
}

static inline void spi_reg_write(volatile uint32_t *regs, uint32_t reg,
				 uint32_t val)
{
	regs[reg / 4] = val;
}

int spi_init(enum spi_bus bus);

/*
 * Transfer building blocks. The FIFOs hold 16 bit words, only the low half
 * of each word written to the TX FIFO goes out. The waits give up after
 * POLL_TRIES reads and return false.
 */
void spi_rx_drain(enum spi_bus bus);
bool spi_rx_pending(enum spi_bus bus);
bool spi_rx_pop(enum spi_bus bus, uint32_t *word);
bool spi_tx_push(enum spi_bus bus, uint32_t word);
void spi_transfer_start(enum spi_bus bus, uint32_t control);
bool spi_transfer_flush(enum spi_bus bus);
bool spi_transfer_stop(enum spi_bus bus);

/*
 * Plain transfers: the data goes through the FIFOs as little endian 16 bit
 * words.
 */
void spi_write(enum spi_bus bus, const void *buffer, size_t size);
size_t spi_read(enum spi_bus bus, void *buffer, size_t size);

#endif
