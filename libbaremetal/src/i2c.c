/* SPDX-License-Identifier: MIT */
#include "i2c.h"
#include "utils.h"

#define I2C0_BASE_ADDR 0xE0500000
#define I2C1_BASE_ADDR 0xE0510000

#define I2C_REGS(i) ((void *)((i) == 0 ? I2C0_BASE_ADDR : I2C1_BASE_ADDR))

#define I2C_REG_TX_FIFO	      0x00
#define I2C_REG_RX_FIFO	      0x04
#define I2C_REG_TX_FIFO_RESET 0x08
#define I2C_REG_RX_FIFO_RESET 0x0C
#define I2C_REG_ADDR	      0x10
#define I2C_REG_COMMAND	      0x14
#define I2C_REG_SPEED	      0x18
#define I2C_REG_BUSY	      0x1C
#define I2C_REG_INT_STATUS    0x28 /* Write back to clear */
#define I2C_REG_INT_ENABLE    0x2C

/* Commands, with the byte count in bits 8 and up */
#define I2C_CMD_COUNT(n) ((n) << 8)
#define I2C_CMD_WRITE	 0x02
#define I2C_CMD_STOP	 0x04
#define I2C_CMD_RESTART	 0x05
#define I2C_CMD_INIT	 0x07
#define I2C_CMD_READ	 0x13

static inline uint32_t i2c_reg_read(volatile uint32_t *regs, uint32_t reg)
{
	return regs[reg / 4];
}

static inline void i2c_reg_write(volatile uint32_t *regs, uint32_t reg,
				 uint32_t val)
{
	regs[reg / 4] = val;
}

/* False if the controller stays busy, a device holding the bus */
static inline bool i2c_wait_busy(volatile uint32_t *i2c_regs)
{
	return POLL_UNTIL(!i2c_reg_read(i2c_regs, I2C_REG_BUSY), POLL_TRIES);
}

static void i2c_start(volatile uint32_t *i2c_regs, uint8_t addr)
{
	i2c_reg_write(i2c_regs, I2C_REG_TX_FIFO_RESET, 1);
	i2c_reg_write(i2c_regs, I2C_REG_RX_FIFO_RESET, 1);
	i2c_reg_write(i2c_regs, I2C_REG_ADDR, addr >> 1);
}

static bool i2c_command(volatile uint32_t *i2c_regs, uint32_t cmd)
{
	i2c_reg_write(i2c_regs, I2C_REG_COMMAND, cmd);
	return i2c_wait_busy(i2c_regs);
}

static void i2c_push(volatile uint32_t *i2c_regs, const uint8_t *buffer,
		     size_t size)
{
	for (size_t i = 0; i < size; i++)
		i2c_reg_write(i2c_regs, I2C_REG_TX_FIFO, buffer[i]);
}

static void i2c_pull(volatile uint32_t *i2c_regs, uint8_t *buffer, size_t size)
{
	for (size_t i = 0; i < size; i++)
		buffer[i] = i2c_reg_read(i2c_regs, I2C_REG_RX_FIFO);
}

void i2c_init_bus(enum i2c_bus bus)
{
	volatile uint32_t *i2c_regs = I2C_REGS(bus);

	i2c_reg_write(i2c_regs, I2C_REG_INT_ENABLE, 0x100F70F);
	i2c_reg_write(i2c_regs, I2C_REG_TX_FIFO_RESET, 1);
	i2c_reg_write(i2c_regs, I2C_REG_RX_FIFO_RESET, 1);
	i2c_reg_write(i2c_regs, I2C_REG_COMMAND, I2C_CMD_INIT);
	dsb();

	i2c_wait_busy(i2c_regs);

	i2c_reg_write(i2c_regs, I2C_REG_INT_STATUS,
		      i2c_reg_read(i2c_regs, I2C_REG_INT_STATUS));
	i2c_reg_write(i2c_regs, I2C_REG_INT_ENABLE, 0x1000000);

	i2c_reg_write(i2c_regs, I2C_REG_SPEED, 4);
}

int i2c_transfer_write(enum i2c_bus bus, uint8_t addr, const void *buffer,
		       size_t size)
{
	volatile uint32_t *i2c_regs = I2C_REGS(bus);
	bool ok;

	i2c_start(i2c_regs, addr);
	i2c_push(i2c_regs, buffer, size);
	ok = i2c_command(i2c_regs, I2C_CMD_COUNT(size) | I2C_CMD_WRITE);
	ok &= i2c_command(i2c_regs, I2C_CMD_STOP);

	return ok ? 0 : -1;
}

int i2c_transfer_read(enum i2c_bus bus, uint8_t addr, void *buffer, size_t size)
{
	volatile uint32_t *i2c_regs = I2C_REGS(bus);
	bool ok;

	i2c_start(i2c_regs, addr);
	ok = i2c_command(i2c_regs, I2C_CMD_COUNT(size) | I2C_CMD_READ);
	i2c_pull(i2c_regs, buffer, size);
	ok &= i2c_command(i2c_regs, I2C_CMD_STOP);

	return ok ? 0 : -1;
}

int i2c_transfer_write_read(enum i2c_bus bus, uint8_t addr,
			    const void *write_buffer, size_t write_size,
			    void *read_buffer, size_t read_size)
{
	volatile uint32_t *i2c_regs = I2C_REGS(bus);
	bool ok;

	i2c_start(i2c_regs, addr);
	i2c_push(i2c_regs, write_buffer, write_size);
	ok = i2c_command(i2c_regs, I2C_CMD_COUNT(write_size) | I2C_CMD_WRITE);
	ok &= i2c_command(i2c_regs, I2C_CMD_RESTART);
	ok &= i2c_command(i2c_regs, I2C_CMD_COUNT(read_size) | I2C_CMD_READ);
	i2c_pull(i2c_regs, read_buffer, read_size);
	ok &= i2c_command(i2c_regs, I2C_CMD_STOP);

	return ok ? 0 : -1;
}
