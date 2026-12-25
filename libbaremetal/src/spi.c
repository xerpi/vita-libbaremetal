/* SPDX-License-Identifier: MIT */
#include "spi.h"
#include "pervasive.h"
#include "utils.h"

#define SPI0_BASE ((void *)0xE0A00000)
#define SPI1_BASE ((void *)0xE0A10000)
#define SPI2_BASE ((void *)0xE0A20000)

/* All registers are 0 after a reset. The interrupt of SPI 2 is 0xEA */
#define SPI_REG_RX_FIFO	      0x00
#define SPI_REG_TX_FIFO	      0x04
#define SPI_REG_CONTROL	      0x08
/*
 * The bus clock is 48 MHz / 2^n. SPI 1 and 2 can also run from 47.57 MHz, see
 * PERVASIVE_BASECLK_REG_SDIF_SPI.
 */
#define SPI_REG_CLOCK_DIV     0x0C
#define SPI_REG_START	      0x10
#define SPI_REG_FORMAT	      0x14
#define SPI_REG_FIFO_CLEAR    0x18
#define SPI_REG_RX_TRIGGER    0x1C /* RX level that raises SPI_INT_RX_LEVEL */
#define SPI_REG_INT_ENABLE    0x20 /* Same bits as INT_STATUS */
#define SPI_REG_INT_STATUS    0x24 /* Write 1 to clear */
#define SPI_REG_RX_FIFO_LEVEL 0x28 /* Words in the FIFO, 0 to 128 */
#define SPI_REG_TX_FIFO_LEVEL 0x2C

/* CONTROL bits, the others cannot be written */
#define SPI_CONTROL_MASTER BIT(0) /* Drive the clock, else the device does */
/*
 * The usual SPI modes. With both at 0 and both at 1 the input is taken at the rising edge,
 * with one of them at the falling edge. PHASE takes it at the second edge, with POLARITY the
 * clock is high between transfers.
 */
#define SPI_CONTROL_CLOCK_PHASE	   BIT(16)
#define SPI_CONTROL_CLOCK_POLARITY BIT(17)

#define SPI_CLOCK_DIV_MASK	  GENMASK(2, 0)
/*
 * Take the input one period of the 48 MHz later (21 ns), with any divider. For a device that
 * answers late: the motion sensor can only be read at 12 MHz with it.
 */
#define SPI_CLOCK_DIV_SAMPLE_LATE BIT(31)

#define SPI_RX_TRIGGER_MASK GENMASK(7, 0) /* 0 is off */

/* The TX FIFO holds 128 words, stop one short of it */
#define SPI_TX_FIFO_FULL 0x7F

/* Set to start a transfer, clear to stop it, reads back the state */
#define SPI_START_RUN BIT(0)

/* INT_STATUS and INT_ENABLE bits */
#define SPI_INT_RX_LEVEL BIT(0) /* RX_TRIGGER words or more in the RX FIFO */
#define SPI_INT_RX_EMPTY BIT(8) /* Word read from an empty RX FIFO */
#define SPI_INT_RX_FULL	 BIT(9) /* Word received with the RX FIFO full */
/* The device drives the clock and a word starts with the TX FIFO empty */
#define SPI_INT_TX_EMPTY BIT(10)
#define SPI_INT_TX_FULL	 BIT(11) /* Word written to a full TX FIFO */
#define SPI_INT_ALL	 (GENMASK(11, 8) | BIT(0))

/*
 * FORMAT fields. A FIFO word holds 1 to 16 bits, or 1 to 32 when it is WIDE,
 * from bit 0 up and bit 0 goes first on the bus. It takes the time of 16 or 32
 * clocks in any case.
 */
#define SPI_FORMAT_BITS_MASK  GENMASK(4, 0) /* Bits in a word - 1 */
/*
 * What happens in the clocks after the last bit of a shorter word: they are put
 * out too and lost for the data, or only the bits have a clock and the next word
 * goes on right after them. With none of the two there are 2 more clocks of
 * time between the words, the motion sensor could not be read that way.
 */
#define SPI_FORMAT_CLOCK_ALL  BIT(16)
#define SPI_FORMAT_CLOCK_BITS BIT(17)
#define SPI_FORMAT_WIDE	      BIT(31) /* A FIFO word has 32 bits, not 16 */

#define SPI_FORMAT_BITS(n) FIELD_PREP(SPI_FORMAT_BITS_MASK, (n) - 1)
#define SPI_FORMAT_DBI	   SPI_FORMAT_BITS(16)
#define SPI_FORMAT_BYTES   (SPI_FORMAT_CLOCK_BITS | SPI_FORMAT_BITS(8))

#define SPI_FIFO_CLEAR_TX	 BIT(0)
#define SPI_FIFO_CLEAR_RX	 BIT(1)
/* The TX FIFO level must read below 8 after a clear */
#define SPI_TX_FIFO_CLEARED_MASK 0x1F8

static void *const spi_bases[] = {
	[SPI_BUS_0] = SPI0_BASE,
	[SPI_BUS_1] = SPI1_BASE,
	[SPI_BUS_2] = SPI2_BASE,
};

static void spi_power_on(enum spi_bus bus)
{
	pervasive_spi_clock_enable(bus);
	pervasive_spi_reset_disable(bus);
}

static void spi_disable_interrupts(void *base)
{
	write32(0, base + SPI_REG_INT_ENABLE);
	read32(base + SPI_REG_INT_ENABLE);

	dsb();
}

void spi_suspend(enum spi_bus bus)
{
	dsb();
	pervasive_spi_clock_disable(bus);
}

void spi_resume(enum spi_bus bus)
{
	pervasive_spi_clock_enable(bus);
}

void spi_init(enum spi_bus bus)
{
	spi_power_on(bus);
	spi_disable_interrupts(spi_bases[bus]);
}

void spi_init_dbi(enum spi_bus bus, uint32_t clock_div)
{
	void *base = spi_bases[bus];

	spi_power_on(bus);

	write32(SPI_CONTROL_DBI, base + SPI_REG_CONTROL);
	write32(SPI_FORMAT_DBI, base + SPI_REG_FORMAT);
	write32(clock_div, base + SPI_REG_CLOCK_DIV);

	spi_disable_interrupts(base);
}

void spi_init_bytes(enum spi_bus bus, uint32_t clock_div)
{
	void *base = spi_bases[bus];

	spi_power_on(bus);

	write32(SPI_CONTROL_BYTES, base + SPI_REG_CONTROL);
	write32(clock_div, base + SPI_REG_CLOCK_DIV);
	write32(SPI_FORMAT_BYTES, base + SPI_REG_FORMAT);
	write32(0, base + SPI_REG_INT_ENABLE);
	write32(SPI_INT_ALL, base + SPI_REG_INT_STATUS);

	dsb();
}

/* Drop what is left in the RX FIFO from the previous transfer */
void spi_rx_drain(enum spi_bus bus)
{
	const void *base = spi_bases[bus];

	while (read32(base + SPI_REG_RX_FIFO_LEVEL))
		read32(base + SPI_REG_RX_FIFO);
}

bool spi_rx_pending(enum spi_bus bus)
{
	return read32(spi_bases[bus] + SPI_REG_RX_FIFO_LEVEL) != 0;
}

/* Wait for a word in the RX FIFO and take it */
bool spi_rx_pop(enum spi_bus bus, uint32_t *word)
{
	const void *base = spi_bases[bus];

	if (!POLL_UNTIL(read32(base + SPI_REG_RX_FIFO_LEVEL), POLL_TRIES))
		return false;

	*word = read32(base + SPI_REG_RX_FIFO);
	return true;
}

/* Wait for room in the TX FIFO and add a word */
bool spi_tx_push(enum spi_bus bus, uint32_t word)
{
	void *base = spi_bases[bus];
	bool room;

	room = POLL_UNTIL(read32(base + SPI_REG_TX_FIFO_LEVEL) !=
				  SPI_TX_FIFO_FULL,
			  POLL_TRIES);

	write32(word, base + SPI_REG_TX_FIFO);
	return room;
}

void spi_transfer_start(enum spi_bus bus, uint32_t control)
{
	void *base = spi_bases[bus];

	write32(control, base + SPI_REG_CONTROL);
	write32(SPI_START_RUN, base + SPI_REG_START);
}

/* Kick the transfer again and wait until the TX FIFO is empty */
bool spi_transfer_flush(enum spi_bus bus)
{
	void *base = spi_bases[bus];

	write32(SPI_START_RUN, base + SPI_REG_START);

	return POLL_UNTIL(!read32(base + SPI_REG_TX_FIFO_LEVEL), POLL_TRIES);
}

bool spi_transfer_stop(enum spi_bus bus)
{
	void *base = spi_bases[bus];
	bool stopped;

	write32(0, base + SPI_REG_START);
	stopped = POLL_UNTIL(!(read32(base + SPI_REG_START) & SPI_START_RUN),
			     POLL_TRIES);
	dsb();

	return stopped;
}

/*
 * Send size bytes, padding the last word with zero. The transfer starts once
 * all the words are in the TX FIFO.
 */
bool spi_write(enum spi_bus bus, const void *buffer, size_t size)
{
	void *base = spi_bases[bus];
	const uint8_t *data = buffer;
	bool ok = true;
	size_t i;

	spi_rx_drain(bus);

	read32(base + SPI_REG_TX_FIFO_LEVEL);
	write32(SPI_INT_RX_FULL | SPI_INT_TX_EMPTY, base + SPI_REG_INT_STATUS);

	for (i = 0; i < size; i += 2) {
		uint32_t word = data[i];

		if (i + 1 < size)
			word |= (uint32_t)data[i + 1] << 8;

		ok &= spi_tx_push(bus, word);
	}

	spi_transfer_start(bus, SPI_CONTROL_PLAIN);
	read32(base + SPI_REG_START);
	dsb();

	return ok;
}

/*
 * Empty the RX FIFO into buffer and end the transfer. Returns how many bytes
 * were received, which can be more than size: the rest is dropped. Returns 0
 * when the transfer does not end.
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

	return spi_transfer_stop(bus) ? i : 0;
}

static bool spi_clear_fifos(void *base)
{
	setbits32(base + SPI_REG_FIFO_CLEAR, SPI_FIFO_CLEAR_RX);
	if (read32(base + SPI_REG_RX_FIFO_LEVEL))
		return false;

	setbits32(base + SPI_REG_FIFO_CLEAR, SPI_FIFO_CLEAR_TX);
	return !(read32(base + SPI_REG_TX_FIFO_LEVEL) &
		 SPI_TX_FIFO_CLEARED_MASK);
}

int spi_transfer(enum spi_bus bus, const void *tx, void *rx, size_t size)
{
	void *base = spi_bases[bus];
	const uint8_t *out = tx;
	uint8_t *in = rx;
	uint32_t word;
	size_t i;
	bool ok;

	if (!size || size > SPI_TRANSFER_MAX_SIZE || !spi_clear_fifos(base))
		return -1;

	for (i = 0; i < size; i++)
		write32(out[i], base + SPI_REG_TX_FIFO);

	write32(SPI_START_RUN, base + SPI_REG_START);
	ok = POLL_UNTIL(read32(base + SPI_REG_START) & SPI_START_RUN,
			POLL_TRIES);

	ok = ok &&
	     POLL_UNTIL(!read32(base + SPI_REG_TX_FIFO_LEVEL), POLL_TRIES);

	for (i = 0; ok && i < size; i++) {
		ok = spi_rx_pop(bus, &word);
		if (ok)
			in[i] = word & 0xFF;
	}

	if (!spi_transfer_stop(bus))
		ok = false;

	return ok ? 0 : -1;
}
