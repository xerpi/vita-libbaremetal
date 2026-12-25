/* SPDX-License-Identifier: MIT */
#ifndef SPI_H
#define SPI_H

#include <stddef.h>
#include <stdint.h>

enum spi_bus {
	SPI_BUS_0 = 0,
	SPI_BUS_1 = 1,
	SPI_BUS_2 = 2,
	SPI_BUS_SYSCON = SPI_BUS_0,
	SPI_BUS_MOTION = SPI_BUS_1,
	SPI_BUS_OLED_LCD = SPI_BUS_2,
};

/*
 * CONTROL values: plain transfers, the panel bus (MIPI DBI) and full duplex
 * byte transfers. Bit 0 makes the controller drive the clock. On its own bus
 * syscon drives it, so plain transfers leave the bit clear. The other bits are in
 * spi.c.
 */
#define SPI_CONTROL_PLAIN 0
#define SPI_CONTROL_DBI	  0x30001
#define SPI_CONTROL_BYTES 0x30001

/* Most bytes spi_transfer() moves at once, the TX FIFO holds one more */
#define SPI_TRANSFER_MAX_SIZE 127

/*
 * Clock dividers for spi_init_dbi(), by panel. The clock is 48 MHz / 2^n, with n
 * from 0 to 7.
 */
#define SPI_CLOCK_DIV_OLED 3 /* 6 MHz */
#define SPI_CLOCK_DIV_LCD  4 /* 3 MHz */

/* The init functions turn the bus clock on, it stays on */
void spi_init(enum spi_bus bus);
/* Set the bus up for MIPI DBI panel commands */
void spi_init_dbi(enum spi_bus bus, uint32_t clock_div);
/* Set the bus up for spi_transfer() */
void spi_init_bytes(enum spi_bus bus, uint32_t clock_div);

/*
 * Gate the bus clock while the bus is idle, and turn it back on before the
 * next transfer. The bus setup stays.
 */
void spi_suspend(enum spi_bus bus);
void spi_resume(enum spi_bus bus);

/*
 * Transfer building blocks. The FIFOs hold 128 words of 16 bits each, only the
 * low half of a word written to the TX FIFO goes out. The hardware can also do 32
 * bits a word, see SPI_FORMAT_WIDE in spi.c. The waits give up after POLL_TRIES
 * reads and return false.
 */
void spi_rx_drain(enum spi_bus bus);
bool spi_rx_pending(enum spi_bus bus);
[[nodiscard]] bool spi_rx_pop(enum spi_bus bus, uint32_t *word);
[[nodiscard]] bool spi_tx_push(enum spi_bus bus, uint32_t word);
void spi_transfer_start(enum spi_bus bus, uint32_t control);
[[nodiscard]] bool spi_transfer_flush(enum spi_bus bus);
[[nodiscard]] bool spi_transfer_stop(enum spi_bus bus);

/*
 * Plain transfers: the data goes through the FIFOs as little endian 16 bit
 * words. spi_write() returns false when the TX FIFO stays full, spi_read() how
 * many bytes came in, or 0 when the transfer does not end.
 */
[[nodiscard]] bool spi_write(enum spi_bus bus, const void *buffer, size_t size);
size_t spi_read(enum spi_bus bus, void *buffer, size_t size);

/*
 * Full duplex transfer after spi_init_bytes(): one byte per FIFO word, the
 * byte received while each byte goes out lands in rx. Returns 0 or -1.
 */
[[nodiscard]] int spi_transfer(enum spi_bus bus, const void *tx, void *rx,
			       size_t size);

#endif
