/* SPDX-License-Identifier: MIT */
#include "gpio.h"
#include "utils.h"

#define GPIO0_BASE_ADDR 0xE20A0000
#define GPIO1_BASE_ADDR 0xE0100000

#define GPIO_REGS(i) ((void *)((i) == 0 ? GPIO0_BASE_ADDR : GPIO1_BASE_ADDR))

#define GPIO_REG_DIRECTION	  0x00
#define GPIO_REG_READ		  0x04
#define GPIO_REG_SET		  0x08
#define GPIO_REG_CLEAR		  0x0C
#define GPIO_REG_INT_MODE(port)	  (0x14 + 4 * ((port) / 16))
#define GPIO_REG_INT_MASK(gate)	  (0x1C + 4 * (gate))
#define GPIO_REG_READ_LATCH	  0x34
#define GPIO_REG_INT_STATUS(gate) (0x38 + 4 * (gate))

#define GPIO_INT_GATES 5

static inline uint32_t gpio_reg_read(volatile uint32_t *regs, uint32_t reg)
{
	return regs[reg / 4];
}

static inline void gpio_reg_write(volatile uint32_t *regs, uint32_t reg,
				  uint32_t val)
{
	regs[reg / 4] = val;
}

/* Interrupts raised and not masked, in any of the gates */
static uint32_t gpio_pending_intr(volatile uint32_t *gpio_regs)
{
	uint32_t pending = 0;

	for (int i = 0; i < GPIO_INT_GATES; i++)
		pending |= gpio_reg_read(gpio_regs, GPIO_REG_INT_STATUS(i)) &
			   ~gpio_reg_read(gpio_regs, GPIO_REG_INT_MASK(i));

	return pending;
}

void gpio_set_port_mode(enum gpio_bus bus, int port, int mode)
{
	volatile uint32_t *gpio_regs = GPIO_REGS(bus);

	gpio_reg_write(
		gpio_regs, GPIO_REG_DIRECTION,
		(gpio_reg_read(gpio_regs, GPIO_REG_DIRECTION) & ~(1 << port)) |
			(mode << port));

	dmb();
}

int gpio_port_read(enum gpio_bus bus, int port)
{
	volatile uint32_t *gpio_regs = GPIO_REGS(bus);

	return (gpio_reg_read(gpio_regs, GPIO_REG_READ) >> port) & 1;
}

void gpio_port_set(enum gpio_bus bus, int port)
{
	volatile uint32_t *gpio_regs = GPIO_REGS(bus);

	gpio_reg_write(gpio_regs, GPIO_REG_SET,
		       gpio_reg_read(gpio_regs, GPIO_REG_SET) | (1 << port));

	gpio_reg_read(gpio_regs, GPIO_REG_READ_LATCH);

	dsb();
}

void gpio_port_clear(enum gpio_bus bus, int port)
{
	volatile uint32_t *gpio_regs = GPIO_REGS(bus);

	gpio_reg_write(gpio_regs, GPIO_REG_CLEAR,
		       gpio_reg_read(gpio_regs, GPIO_REG_CLEAR) | (1 << port));

	gpio_reg_read(gpio_regs, GPIO_REG_READ_LATCH);

	dsb();
}

void gpio_set_intr_mode(enum gpio_bus bus, int port, int mode)
{
	volatile uint32_t *gpio_regs = GPIO_REGS(bus);
	uint32_t reg = GPIO_REG_INT_MODE(port);
	uint32_t off = 2 * (port % 16);
	uint32_t val;

	val = gpio_reg_read(gpio_regs, reg) & ~(3 << off);
	gpio_reg_write(gpio_regs, reg, val | (mode << off));

	dmb();
}

int gpio_query_intr(enum gpio_bus bus, int port)
{
	volatile uint32_t *gpio_regs = GPIO_REGS(bus);

	return (1 << port) & gpio_pending_intr(gpio_regs);
}

int gpio_acquire_intr(enum gpio_bus bus, int port)
{
	uint32_t ret;
	uint32_t mask = 1 << port;
	volatile uint32_t *gpio_regs = GPIO_REGS(bus);

	ret = mask & gpio_pending_intr(gpio_regs);

	for (int i = 0; i < GPIO_INT_GATES; i++)
		gpio_reg_write(gpio_regs, GPIO_REG_INT_STATUS(i), mask);
	dsb();

	return ret;
}
