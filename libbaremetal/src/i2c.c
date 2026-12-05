#include "i2c.h"
#include "utils.h"

#define I2C0_BASE_ADDR 0xE0500000
#define I2C1_BASE_ADDR 0xE0510000

#define I2C_REGS(i) ((void *)((i) == 0 ? I2C0_BASE_ADDR : I2C1_BASE_ADDR))

static inline void i2c_wait_busy(volatile uint32_t *i2c_regs)
{
	while (i2c_regs[7])
		;
}

void i2c_init_bus(int bus)
{
	volatile uint32_t *i2c_regs = I2C_REGS(bus);

	i2c_regs[0xB] = 0x100F70F;
	i2c_regs[2] = 1;
	i2c_regs[3] = 1;
	i2c_regs[5] = 7;
	dsb();

	i2c_wait_busy(i2c_regs);

	i2c_regs[0xA] = i2c_regs[0xA];
	i2c_regs[0xB] = 0x1000000;

	i2c_regs[6] = 4; // or 5?
}

static void i2c_start(volatile uint32_t *i2c_regs, uint8_t addr)
{
	i2c_regs[2] = 1;
	i2c_regs[3] = 1;
	i2c_regs[4] = addr >> 1;
}

static void i2c_command(volatile uint32_t *i2c_regs, uint32_t cmd)
{
	i2c_regs[5] = cmd;
	i2c_wait_busy(i2c_regs);
}

static void i2c_push(volatile uint32_t *i2c_regs, const uint8_t *buffer,
		     int size)
{
	for (int i = 0; i < size; i++)
		i2c_regs[0] = buffer[i];
}

static void i2c_pull(volatile uint32_t *i2c_regs, uint8_t *buffer, int size)
{
	for (int i = 0; i < size; i++)
		buffer[i] = i2c_regs[1];
}

void i2c_transfer_write(int bus, uint8_t addr, const uint8_t *buffer, int size)
{
	volatile uint32_t *i2c_regs = I2C_REGS(bus);

	i2c_start(i2c_regs, addr);
	i2c_push(i2c_regs, buffer, size);
	i2c_command(i2c_regs, (size << 8) | 2);
	i2c_command(i2c_regs, 4);
}

void i2c_transfer_read(int bus, uint8_t addr, uint8_t *buffer, int size)
{
	volatile uint32_t *i2c_regs = I2C_REGS(bus);

	i2c_start(i2c_regs, addr);
	i2c_command(i2c_regs, (size << 8) | 0x13);
	i2c_pull(i2c_regs, buffer, size);
	i2c_command(i2c_regs, 4);
}

void i2c_transfer_write_read(int bus, uint8_t write_addr,
			     const uint8_t *write_buffer, int write_size,
			     uint8_t read_addr, uint8_t *read_buffer,
			     int read_size)
{
	volatile uint32_t *i2c_regs = I2C_REGS(bus);

	i2c_start(i2c_regs, write_addr);
	i2c_push(i2c_regs, write_buffer, write_size);
	i2c_command(i2c_regs, (write_size << 8) | 2);
	i2c_command(i2c_regs, 5);
	i2c_command(i2c_regs, (read_size << 8) | 0x13);
	i2c_pull(i2c_regs, read_buffer, read_size);
	i2c_command(i2c_regs, 4);
}
