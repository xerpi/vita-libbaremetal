/* SPDX-License-Identifier: MIT */
#include "i2c.h"
#include "board.h"
#include "utils.h"

#define I2C0_BASE ((void *)0xE0500000)
#define I2C1_BASE ((void *)0xE0510000)

/* Interrupts 0x8E and 0x8F */
#define I2C_REG_TX_FIFO	      0x00 /* One byte per word */
#define I2C_REG_RX_FIFO	      0x04
#define I2C_REG_TX_FIFO_RESET 0x08 /* I2C_FIFO_RESET */
#define I2C_REG_RX_FIFO_RESET 0x0C
#define I2C_REG_ADDR	      0x10 /* 7 bits, without the read bit */
#define I2C_REG_COMMAND	      0x14 /* I2C_CMD_*, a write starts it */
/*
 * A bit takes 64 << SPEED cycles of the SoC bus clock and 28 (at 55 MHz) to 44
 * (at 222 MHz) more, most likely until the controller sees SCL high. At a bus
 * clock of 222 MHz, which the PS TV starts with, 3 is 400 kHz (Fast mode), 4 is
 * 208 kHz, 5 is 106 kHz (Standard mode) and 6 is 53 kHz. A slower bus clock slows
 * I2C down as much. 2 is 748 kHz, 1 is 1.3 MHz, 0 and 7 are 2.1 MHz, which hangs
 * some devices.
 *
 * The I/O bus runs at half the bus clock, so the controller may as well count
 * 32 << SPEED cycles of that one. The speeds are the same. With 8 no transfer
 * ends.
 */
#define I2C_REG_SPEED	      0x18
#define I2C_REG_BUSY	      0x1C /* Not 0 while a command runs */
#define I2C_REG_FIFO_LEVEL    0x20 /* Bytes in the FIFOs */
#define I2C_REG_COUNT	      0x24 /* Bytes the last commands moved */
#define I2C_REG_INT_STATUS    0x28 /* Write back to clear */
#define I2C_REG_INT_MASK      0x2C /* A set bit turns it off */
/*
 * Three times in units of 2 bus clocks (1 I/O bus clock), 9 ns at 222 MHz.
 *
 * TIMEOUT: a command that takes longer raises I2C_INT_TIMEOUT and still runs to
 * its end. Bits 31:8, 0x80000000 after a reset.
 * STOP_WAIT: how long STOP and RESTART wait after SCL went high. Bits 11:4, 0x210
 * after a reset.
 * STOP_LOW: the part of STOP and RESTART before that takes this long at least.
 * Bits 11:4, 0x10 after a reset.
 */
#define I2C_REG_TIMEOUT	      0x30
#define I2C_REG_STOP_WAIT     0x34
#define I2C_REG_STOP_LOW      0x38
/*
 * The core that makes the signals, the commands drive it. Its registers have the layout of
 * the serial bus interface in Toshiba microcontrollers. No need to touch them. If BUSY
 * stays set, neither INIT nor the reset of the core help, only the reset of the block.
 */
#define I2C_REG_CORE_CONTROL1 0x124 /* Only bit 4 can be read, I2C_CORE_ACK */
#define I2C_REG_CORE_CONTROL2 0x128
#define I2C_REG_CORE_DATA     0x12C /* The byte on the bus, sent or received */
#define I2C_REG_CORE_ADDR     0x130 /* Own address, reads 0xFF */
#define I2C_REG_CORE_STATUS   0x134 /* Read only */

#define I2C_FIFO_LEVEL_RX_MASK GENMASK(15, 8)
#define I2C_FIFO_LEVEL_TX_MASK GENMASK(7, 0)

#define I2C_COUNT_READ_MASK    GENMASK(15, 8)
#define I2C_COUNT_WRITTEN_MASK GENMASK(7, 0)

/* The bits count as they are, so 0x210 is 528 units */
#define I2C_TIMEOUT_MASK   GENMASK(31, 8)
#define I2C_STOP_WAIT_MASK GENMASK(11, 4)
#define I2C_STOP_LOW_MASK  GENMASK(11, 4)

#define I2C_CORE_ACK BIT(4) /* Off for the last byte of a read */

/* CORE_CONTROL2 and CORE_STATUS. 0xF8 makes a start, 0xD8 a stop */
#define I2C_CORE_MASTER	  BIT(7)
#define I2C_CORE_TRANSMIT BIT(6)
#define I2C_CORE_BUS_BUSY BIT(5)
#define I2C_CORE_IDLE	  BIT(4) /* 0 between two bytes */

/* CORE_CONTROL2 only */
#define I2C_CORE_MODE_MASK  GENMASK(3, 2) /* 2 is I2C, 0 and 3 give a NACK */
#define I2C_CORE_RESET_MASK GENMASK(1, 0) /* 2 and then 1 resets the core */

/*
 * CORE_STATUS only. Bits 2:1 stay 0, likely for the own address. When a device holds SDA
 * low, BUS_BUSY is on without a transfer, and a command waits for the bus with no
 * bit in INT_STATUS. A read without I2C_CMD_NACK before the STOP can cause that.
 */
#define I2C_CORE_LOST BIT(3) /* SDA was low for a 1, the core gave up the bus */
#define I2C_CORE_LAST_BIT BIT(0) /* SDA as it was when SCL went high */

/* INT_STATUS and INT_MASK bits */
#define I2C_INT_DONE	 BIT(0)	 /* The write or read went through */
#define I2C_INT_NACK	 BIT(1)	 /* The device did not answer */
#define I2C_INT_STOP	 BIT(2)	 /* The stop condition went out */
#define I2C_INT_RESTART	 BIT(3)	 /* The repeated start went out */
#define I2C_INT_OPEN	 BIT(8)	 /* INIT with no STOP before it */
#define I2C_INT_TIMEOUT	 BIT(9)	 /* Longer than I2C_REG_TIMEOUT */
#define I2C_INT_REFUSED	 BIT(10) /* Command unknown, or another one runs */
#define I2C_INT_TX_SHORT BIT(12) /* Fewer bytes in the TX FIFO than the count */
#define I2C_INT_TX_FULL	 BIT(13) /* Byte written to a full TX FIFO */
/* Read count out of range or no room in the RX FIFO, or a CONTINUE read of 1 byte */
#define I2C_INT_COUNT	 BIT(14)
#define I2C_INT_RX_EMPTY BIT(15) /* Byte read from an empty RX FIFO */
#define I2C_INT_ERRORS	 (GENMASK(15, 12) | GENMASK(10, 8)) /* Bits 8 to 15 */
#define I2C_INT_RX_TAKEN BIT(24) /* A byte was taken from the RX FIFO */
#define I2C_INT_EVENTS \
	(I2C_INT_DONE | I2C_INT_NACK | I2C_INT_STOP | I2C_INT_RESTART)

/* Bytes each FIFO holds, and the most one command moves */
#define I2C_FIFO_SIZE 64

#define I2C_FIFO_RESET 1

/* Commands. A write or read takes the byte count, 1 to 64 */
#define I2C_CMD_COUNT_MASK GENMASK(14, 8)
#define I2C_CMD_COUNT(n)   ((n) << 8)
#define I2C_CMD_WRITE	   0x02 /* Start, address, bytes of the TX FIFO */
#define I2C_CMD_READ	   0x03 /* Start, address, bytes to the RX FIFO */
#define I2C_CMD_STOP	   0x04
#define I2C_CMD_RESTART	   0x05 /* Only after a write or read, else it hangs */
#define I2C_CMD_INIT	   0x07 /* Resets the controller */

/* Go on with the write or read before, without a start and an address */
#define I2C_CMD_CONTINUE BIT(3)
/* NACK the last byte of a read, else it goes on with another read command */
#define I2C_CMD_NACK	 BIT(4)

static void *const i2c_bases[] = {
	[I2C_BUS_0] = I2C0_BASE,
	[I2C_BUS_1] = I2C1_BASE,
};

/* False if the controller stays busy, a device holding the bus */
static inline bool i2c_wait_busy(const void *base)
{
	return POLL_UNTIL(!read32(base + I2C_REG_BUSY), POLL_TRIES);
}

static void i2c_clear_status(void *base)
{
	write32(read32(base + I2C_REG_INT_STATUS), base + I2C_REG_INT_STATUS);
}

static void i2c_start(void *base, uint8_t addr)
{
	write32(I2C_FIFO_RESET, base + I2C_REG_TX_FIFO_RESET);
	write32(I2C_FIFO_RESET, base + I2C_REG_RX_FIFO_RESET);
	i2c_clear_status(base);
	write32(addr >> 1, base + I2C_REG_ADDR);
}

/* False if the controller stays busy, on a NACK and on an error */
static bool i2c_command(void *base, uint32_t cmd)
{
	uint32_t status;

	write32(cmd, base + I2C_REG_COMMAND);
	if (!i2c_wait_busy(base))
		return false;

	status = read32(base + I2C_REG_INT_STATUS);
	write32(status, base + I2C_REG_INT_STATUS);
	return !(status & (I2C_INT_NACK | I2C_INT_ERRORS));
}

static bool i2c_write_data(void *base, const uint8_t *data, size_t size)
{
	uint32_t cmd = I2C_CMD_WRITE;

	while (size) {
		const size_t part = min(size, I2C_FIFO_SIZE);

		for (size_t i = 0; i < part; i++)
			write32(data[i], base + I2C_REG_TX_FIFO);
		if (!i2c_command(base, I2C_CMD_COUNT(part) | cmd))
			return false;

		cmd |= I2C_CMD_CONTINUE;
		data += part;
		size -= part;
	}

	return true;
}

static bool i2c_read_data(void *base, uint8_t *data, size_t size)
{
	uint32_t cmd = I2C_CMD_READ;

	while (size) {
		size_t part = min(size, I2C_FIFO_SIZE);

		/* A read command that continues takes 2 bytes or more */
		if (size - part == 1)
			part--;
		if (part == size)
			cmd |= I2C_CMD_NACK;
		if (!i2c_command(base, I2C_CMD_COUNT(part) | cmd))
			return false;
		for (size_t i = 0; i < part; i++)
			data[i] = read32(base + I2C_REG_RX_FIFO);

		cmd |= I2C_CMD_CONTINUE;
		data += part;
		size -= part;
	}

	return true;
}

void i2c_init_bus(enum i2c_bus bus)
{
	void *base = i2c_bases[bus];

	write32(I2C_INT_RX_TAKEN | I2C_INT_ERRORS | I2C_INT_EVENTS,
		base + I2C_REG_INT_MASK);
	write32(I2C_FIFO_RESET, base + I2C_REG_TX_FIFO_RESET);
	write32(I2C_FIFO_RESET, base + I2C_REG_RX_FIFO_RESET);
	write32(I2C_CMD_INIT, base + I2C_REG_COMMAND);
	dsb();

	i2c_wait_busy(base);

	i2c_clear_status(base);
	write32(I2C_INT_RX_TAKEN, base + I2C_REG_INT_MASK);

	write32(board_get()->i2c_speed, base + I2C_REG_SPEED);
}

int i2c_transfer_write(enum i2c_bus bus, uint8_t addr, const void *buffer,
		       size_t size)
{
	void *base = i2c_bases[bus];
	bool ok;

	if (!size)
		return -1;

	i2c_start(base, addr);
	ok = i2c_write_data(base, buffer, size);
	/* Also after a failure, to free the bus */
	ok &= i2c_command(base, I2C_CMD_STOP);

	return ok ? 0 : -1;
}

int i2c_transfer_read(enum i2c_bus bus, uint8_t addr, void *buffer, size_t size)
{
	void *base = i2c_bases[bus];
	bool ok;

	if (!size)
		return -1;

	i2c_start(base, addr);
	ok = i2c_read_data(base, buffer, size);
	ok &= i2c_command(base, I2C_CMD_STOP);

	return ok ? 0 : -1;
}

int i2c_transfer_write_read(enum i2c_bus bus, uint8_t addr,
			    const void *write_buffer, size_t write_size,
			    void *read_buffer, size_t read_size)
{
	void *base = i2c_bases[bus];
	bool ok;

	if (!write_size || !read_size)
		return -1;

	i2c_start(base, addr);
	ok = i2c_write_data(base, write_buffer, write_size) &&
	     i2c_command(base, I2C_CMD_RESTART) &&
	     i2c_read_data(base, read_buffer, read_size);
	ok &= i2c_command(base, I2C_CMD_STOP);

	return ok ? 0 : -1;
}
