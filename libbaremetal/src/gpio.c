/* SPDX-License-Identifier: MIT */
#include "gpio.h"
#include "utils.h"

#define GPIO0_BASE_ADDR 0xE20A0000
#define GPIO1_BASE_ADDR 0xE0100000

#define GPIO_BASE(i) ((void *)((i) == 0 ? GPIO0_BASE_ADDR : GPIO1_BASE_ADDR))

#define GPIO_REG_DIRECTION	  0x00
#define GPIO_REG_READ		  0x04
#define GPIO_REG_SET		  0x08
#define GPIO_REG_CLEAR		  0x0C
#define GPIO_REG_INT_MODE(port)	  (0x14 + 4 * ((port) / 16))
#define GPIO_REG_INT_MASK(gate)	  (0x1C + 4 * (gate))
#define GPIO_REG_READ_LATCH	  0x34
#define GPIO_REG_INT_STATUS(gate) (0x38 + 4 * (gate))

#define GPIO_INT_GATES 5

/* Interrupts raised and not masked, in any of the gates */
static uint32_t gpio_pending_intr(void *base)
{
	uint32_t pending = 0;

	for (int i = 0; i < GPIO_INT_GATES; i++)
		pending |= read32(base + GPIO_REG_INT_STATUS(i)) &
			   ~read32(base + GPIO_REG_INT_MASK(i));

	return pending;
}

void gpio_set_port_mode(enum gpio_bus bus, int port, int mode)
{
	void *base = GPIO_BASE(bus);

	clrsetbits32(base + GPIO_REG_DIRECTION, 1 << port, mode << port);

	dmb();
}

int gpio_port_read(enum gpio_bus bus, int port)
{
	void *base = GPIO_BASE(bus);

	return (read32(base + GPIO_REG_READ) >> port) & 1;
}

void gpio_port_set(enum gpio_bus bus, int port)
{
	void *base = GPIO_BASE(bus);

	setbits32(base + GPIO_REG_SET, 1 << port);

	read32(base + GPIO_REG_READ_LATCH);

	dsb();
}

void gpio_port_clear(enum gpio_bus bus, int port)
{
	void *base = GPIO_BASE(bus);

	setbits32(base + GPIO_REG_CLEAR, 1 << port);

	read32(base + GPIO_REG_READ_LATCH);

	dsb();
}

void gpio_set_intr_mode(enum gpio_bus bus, int port, int mode)
{
	void *base = GPIO_BASE(bus);
	uint32_t off = 2 * (port % 16);

	clrsetbits32(base + GPIO_REG_INT_MODE(port), 3 << off, mode << off);

	dmb();
}

int gpio_query_intr(enum gpio_bus bus, int port)
{
	void *base = GPIO_BASE(bus);

	return (1 << port) & gpio_pending_intr(base);
}

int gpio_acquire_intr(enum gpio_bus bus, int port)
{
	uint32_t ret;
	uint32_t mask = 1 << port;
	void *base = GPIO_BASE(bus);

	ret = mask & gpio_pending_intr(base);

	for (int i = 0; i < GPIO_INT_GATES; i++)
		write32(mask, base + GPIO_REG_INT_STATUS(i));
	dsb();

	return ret;
}
