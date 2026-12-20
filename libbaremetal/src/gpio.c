/* SPDX-License-Identifier: MIT */
#include "gpio.h"
#include "utils.h"

#define GPIO0_BASE ((void *)0xE20A0000)
#define GPIO1_BASE ((void *)0xE0100000)

#define GPIO_REG_DIRECTION	  0x00
#define GPIO_REG_READ		  0x04
#define GPIO_REG_SET		  0x08 /* A 1 drives the port high */
#define GPIO_REG_CLEAR		  0x0C /* A 1 drives the port low */
#define GPIO_REG_INT_MODE(port)	  (0x14 + 4 * ((port) / 16))
#define GPIO_REG_INT_MASK(gate)	  (0x1C + 4 * (gate))
#define GPIO_REG_READ_LATCH	  0x34
#define GPIO_REG_INT_STATUS(gate) (0x38 + 4 * (gate))

#define GPIO_INT_GATES 5

/* INT_MODE: a 2 bit GPIO_INT_MODE_* field per port, 16 ports a register */
#define GPIO_INT_MODE_SHIFT(port) (2 * ((port) % 16))
#define GPIO_INT_MODE_FIELD	  3

static void *const gpio_bases[] = {
	[GPIO_BUS_0] = GPIO0_BASE,
	[GPIO_BUS_1] = GPIO1_BASE,
};

/* Interrupts raised and not masked, in any of the gates */
static uint32_t gpio_pending_intr(const void *base)
{
	uint32_t pending = 0;

	for (int i = 0; i < GPIO_INT_GATES; i++) {
		pending |= read32(base + GPIO_REG_INT_STATUS(i)) &
			   ~read32(base + GPIO_REG_INT_MASK(i));
	}

	return pending;
}

void gpio_set_port_mode(enum gpio_bus bus, int port, int mode)
{
	void *base = gpio_bases[bus];

	clrsetbits32(base + GPIO_REG_DIRECTION, 1 << port, mode << port);

	dmb();
}

int gpio_port_read(enum gpio_bus bus, int port)
{
	const void *base = gpio_bases[bus];

	return (read32(base + GPIO_REG_READ) >> port) & 1;
}

void gpio_port_set(enum gpio_bus bus, int port)
{
	void *base = gpio_bases[bus];

	write32(1 << port, base + GPIO_REG_SET);

	read32(base + GPIO_REG_READ_LATCH);

	dsb();
}

void gpio_port_clear(enum gpio_bus bus, int port)
{
	void *base = gpio_bases[bus];

	write32(1 << port, base + GPIO_REG_CLEAR);

	read32(base + GPIO_REG_READ_LATCH);

	dsb();
}

void gpio_set_intr_mode(enum gpio_bus bus, int port, int mode)
{
	void *base = gpio_bases[bus];
	const uint32_t shift = GPIO_INT_MODE_SHIFT(port);

	clrsetbits32(base + GPIO_REG_INT_MODE(port),
		     GPIO_INT_MODE_FIELD << shift, mode << shift);

	dmb();
}

int gpio_query_intr(enum gpio_bus bus, int port)
{
	const void *base = gpio_bases[bus];

	return (1 << port) & gpio_pending_intr(base);
}

int gpio_acquire_intr(enum gpio_bus bus, int port)
{
	uint32_t ret;
	const uint32_t mask = 1 << port;
	void *base = gpio_bases[bus];

	ret = mask & gpio_pending_intr(base);

	for (int i = 0; i < GPIO_INT_GATES; i++)
		write32(mask, base + GPIO_REG_INT_STATUS(i));
	dsb();

	return ret;
}
