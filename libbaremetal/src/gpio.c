/* SPDX-License-Identifier: MIT */
#include "gpio.h"
#include "utils.h"

#define GPIO0_BASE ((void *)0xE20A0000)
#define GPIO1_BASE ((void *)0xE0100000)

/*
 * One bit per port, except in INT_MODE. 0x10 and 0x30 read 0, their purpose is
 * unknown.
 */
#define GPIO_REG_DIRECTION	  0x00 /* 1 is an output */
#define GPIO_REG_READ		  0x04 /* Level of the pins, also of outputs */
#define GPIO_REG_SET		  0x08 /* A 1 drives the port high */
#define GPIO_REG_CLEAR		  0x0C /* A 1 drives the port low */
#define GPIO_REG_INT_MODE(port)	  (0x14 + 4 * ((port) / 16))
#define GPIO_REG_INT_MASK(gate)	  (0x1C + 4 * (gate)) /* 1 is masked */
/* A write sets the level of all outputs at once, a read is the same as READ */
#define GPIO_REG_OUTPUT		  0x34
/*
 * Events of the inputs, a 1 clears one. They show up here even when they are
 * masked. Each gate has its own copy. An output gives no events.
 */
#define GPIO_REG_INT_STATUS(gate) (0x38 + 4 * (gate))

/* Each gate is an interrupt line, on GPIO_BUS_0 they are 248 to 252 */
#define GPIO_INT_GATES 5

/* INT_MODE: a 2 bit GPIO_INT_MODE_* field per port, 16 ports a register */
#define GPIO_INT_MODE_SHIFT(port) (2 * ((port) % 16))
#define GPIO_INT_MODE_MASK	  GENMASK(1, 0)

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

	/* Wait until the write has arrived */
	read32(base + GPIO_REG_OUTPUT);

	dsb();
}

void gpio_port_clear(enum gpio_bus bus, int port)
{
	void *base = gpio_bases[bus];

	write32(1 << port, base + GPIO_REG_CLEAR);

	/* Wait until the write has arrived */
	read32(base + GPIO_REG_OUTPUT);

	dsb();
}

void gpio_set_intr_mode(enum gpio_bus bus, int port, int mode)
{
	void *base = gpio_bases[bus];
	const uint32_t shift = GPIO_INT_MODE_SHIFT(port);

	clrsetbits32(base + GPIO_REG_INT_MODE(port),
		     GPIO_INT_MODE_MASK << shift, mode << shift);

	dmb();
}

int gpio_query_intr(enum gpio_bus bus, int port)
{
	const void *base = gpio_bases[bus];

	return (1 << port) & gpio_pending_intr(base);
}

void gpio_ack_intr(enum gpio_bus bus, int port)
{
	void *base = gpio_bases[bus];

	for (int i = 0; i < GPIO_INT_GATES; i++)
		write32(1 << port, base + GPIO_REG_INT_STATUS(i));
	dsb();
}
