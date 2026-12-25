/* SPDX-License-Identifier: MIT */
#include <stdarg.h>
#include <stdio.h>
#include "uart.h"
#include "pervasive_regs.h"
#include "utils.h"

#define UART0_BASE ((void *)0xE2030000)
#define UART1_BASE ((void *)0xE2040000)
#define UART2_BASE ((void *)0xE2050000)
#define UART3_BASE ((void *)0xE2060000)
#define UART4_BASE ((void *)0xE2070000)
#define UART5_BASE ((void *)0xE2080000)
#define UART6_BASE ((void *)0xE2090000)

/*
 * The seven UARTs are the same. Interrupt 224 + bus.
 *
 * The bit clock comes from one of two places:
 * - DIVIDER 1: the UART clock of the SoC (PERVASIVE_UART_CLOCK_REG) / 16. It has
 *   its own divider and does not change with the bus clock. The driver uses this.
 * - DIVIDER 2 and up: I/O bus clock / (16 * (DIVIDER + H / (H + L))), with H and
 *   L from FRACTION. It changes with the bus clock.
 *
 * START: a 1 starts the port after its reset, before that nothing is sent. It reads 0,
 * and a 0 does nothing: a port that runs goes on until its reset.
 *
 * TX_BREAK: bit 0 sends a break after the byte that is going out. TX stays low while it is
 * set, in whole frames, and the FIFO keeps its data until then.
 */
#define UART_REG_START	    0x04
#define UART_REG_RUNNING    0x08 /* Read only, 1 once it runs. Also 0x0C */
#define UART_REG_DIVIDER    0x10 /* 0 stops, 1 is the UART clock */
#define UART_REG_FRACTION   0x14 /* UART_FRACTION_*, not used with DIVIDER 1 */
#define UART_REG_MODE	    0x20
#define UART_REG_TX_BREAK   0x24
#define UART_REG_STATUS	    0x28
#define UART_REG_FLOW	    0x30
/* Event RX_TIMEOUT this many times 10 bits after the last byte, 0 is off */
#define UART_REG_RX_TIMEOUT 0x40
/* UART_INT_* bits. A 1 in the mask turns one off, it then also reads 0 */
#define UART_REG_INT_MASK   0x50
#define UART_REG_INT_CLEAR  0x54
#define UART_REG_INT_STATUS 0x5C
#define UART_REG_FIFO_TRIGGER 0x60
#define UART_REG_FIFO_RESET   0x64 /* Write only */
#define UART_REG_FIFO_LEVEL   0x68 /* Both FIFOs hold 32 bytes */
#define UART_REG_TX_FIFO      0x70
#define UART_REG_RX_FIFO      0x78

#define UART_START    BIT(0)
#define UART_TX_BREAK BIT(0)

#define UART_DIVIDER_UART_CLOCK 1

/* Reset value 1: H is 0, no fraction. Never write 0 */
#define UART_FRACTION_H_MASK GENMASK(15, 8)
#define UART_FRACTION_L_MASK GENMASK(7, 0)

#define UART_MODE_DATA_BITS_MASK GENMASK(1, 0) /* Data bits - 5 */
#define UART_MODE_STOP_2	 BIT(2)	       /* 1.5 with 5 data bits */
#define UART_MODE_PARITY	 BIT(3)
#define UART_MODE_PARITY_MASK	 GENMASK(5, 4)
#define UART_PARITY_ODD		 0
#define UART_PARITY_EVEN	 1
#define UART_PARITY_MARK	 2 /* Always 1 */
#define UART_PARITY_SPACE	 3 /* Always 0 */

#define UART_STATUS_RX_TRIGGER BIT(0) /* RX level reached its trigger */
#define UART_STATUS_TX_TRIGGER BIT(8) /* TX level is below its trigger */
#define UART_STATUS_TX_IDLE    BIT(9) /* Nothing left to send */

#define UART_FLOW_RTS	   BIT(0) /* RTS follows the RX trigger */
#define UART_FLOW_CTS	   BIT(1) /* Send only when CTS allows it */
#define UART_FLOW_LOOPBACK BIT(4) /* Connect TX to RX inside */

#define UART_INT_RX_TRIGGER    BIT(0)
#define UART_INT_RX_OVERRUN    BIT(1)
#define UART_INT_PARITY_ERROR  BIT(2)
#define UART_INT_FRAMING_ERROR BIT(3)
#define UART_INT_BREAK	    BIT(4) /* A frame of zeros, also as the stop bit */
#define UART_INT_RX_EMPTY   BIT(5) /* RX_FIFO was read while empty */
#define UART_INT_RX_TIMEOUT BIT(6) /* There is no event 7 */
#define UART_INT_TX_TRIGGER BIT(8)
#define UART_INT_TX_IDLE    BIT(9)
#define UART_INT_TX_OVERRUN BIT(10) /* TX_FIFO was written while full */
#define UART_INT_ALL	    (GENMASK(10, 8) | GENMASK(6, 0))

/*
 * 0 to 3, also when the FIFOs ask for the next block of a DMA transfer, see DMAC4_REQUEST_UART.
 * Such a block is the RX trigger when it receives, and fits on top of the TX trigger when it sends.
 */
#define UART_FIFO_TRIGGER_TX_MASK GENMASK(9, 8) /* Below 1, 4, 8 or 16 */
#define UART_FIFO_TRIGGER_RX_MASK GENMASK(1, 0) /* 1, 4, 8 or 16 bytes */

/* A 1 empties the FIFO. No effect is known for bit 16 */
#define UART_FIFO_RESET_RX     BIT(0)
#define UART_FIFO_RESET_TX     BIT(8)
#define UART_FIFO_RESET_UNK_16 BIT(16)

#define UART_FIFO_LEVEL_TX_MASK GENMASK(13, 8)
#define UART_FIFO_LEVEL_RX_MASK GENMASK(5, 0)

/* What a read of RX_FIFO gives next to the byte */
#define UART_RX_FIFO_PARITY_ERROR  BIT(8)
#define UART_RX_FIFO_FRAMING_ERROR BIT(9)
#define UART_RX_FIFO_BREAK	   BIT(10)
#define UART_RX_FIFO_DATA_MASK	   GENMASK(7, 0)

/* 8 data bits, one stop bit, no parity */
#define UART_MODE_INIT FIELD_PREP(UART_MODE_DATA_BITS_MASK, 8 - 5)
#define UART_FIFO_TRIGGER_INIT                      \
	(FIELD_PREP(UART_FIFO_TRIGGER_TX_MASK, 3) | \
	 FIELD_PREP(UART_FIFO_TRIGGER_RX_MASK, 3))
/* The TX FIFO keeps what is still in it */
#define UART_FIFO_RESET_INIT (UART_FIFO_RESET_UNK_16 | UART_FIFO_RESET_RX)

struct uart_baudrate {
	uint32_t baudrate;
	uint32_t clkgen;
};

/*
 * The baud rate is the source clock / (16 * n), with n in bits 15:0. Bits
 * 17:16 choose the source: 1 is the 48 MHz of the clock generator, 2 is
 * 190.29 MHz made from its 37 MHz. So the two fast rates are 0.7 % low, and
 * 1.2 % while the clock generator has a spread spectrum of 1 %. n must be 4 or
 * more with source 2.
 */

/* clang-format off */
static const struct uart_baudrate baudrate_table[] = {
	{     300, 0x12710 },
	{     600, 0x11388 },
	{    1200, 0x109C4 },
	{    2400, 0x104E2 },
	{    4800, 0x10271 },
	{    9600, 0x10139 },
	{   14400, 0x100D0 },
	{   19200, 0x1009C },
	{   28800, 0x10068 },
	{   38400, 0x1004E },
	{   57600, 0x10034 },
	{  115200, 0x1001A },
	{  230400, 0x1000D },
	{  250000, 0x1000C },
	{  460800, 0x2001A },
	{  921600, 0x2000D },
	{ 3000000, 0x10001 },
};
/* clang-format on */

static void *const uart_bases[] = {
	UART0_BASE, UART1_BASE, UART2_BASE, UART3_BASE,
	UART4_BASE, UART5_BASE, UART6_BASE,
};

static uint32_t value_for_baudrate(uint32_t baudrate)
{
	for (size_t i = 0; i < ARRAY_SIZE(baudrate_table); i++)
		if (baudrate == baudrate_table[i].baudrate)
			return baudrate_table[i].clkgen;

	return 0;
}

int uart_init(int bus, uint32_t baudrate)
{
	void *base = uart_bases[bus];
	uint32_t value;

	value = value_for_baudrate(baudrate);
	if (!value)
		return -1;

	write32(0, base + UART_REG_START);

	write32(value,
		PERVASIVE_UART_CLOCK_BASE + PERVASIVE_UART_CLOCK_REG(bus));

	write32(UART_MODE_INIT, base + UART_REG_MODE);
	write32(UART_DIVIDER_UART_CLOCK, base + UART_REG_DIVIDER);
	write32(0, base + UART_REG_FLOW);
	write32(UART_FIFO_TRIGGER_INIT, base + UART_REG_FIFO_TRIGGER);
	write32(0, base + UART_REG_RX_TIMEOUT);
	write32(0, base + UART_REG_INT_MASK);
	write32(UART_FIFO_RESET_INIT, base + UART_REG_FIFO_RESET);

	write32(UART_START, base + UART_REG_START);

	uart_wait_ready(bus);

	return 0;
}

void uart_wait_ready(int bus)
{
	const void *base = uart_bases[bus];

	while (!(read32(base + UART_REG_STATUS) & UART_STATUS_TX_IDLE))
		dmb();
}

void uart_write(int bus, uint32_t data)
{
	void *base = uart_bases[bus];

	while (!(read32(base + UART_REG_STATUS) & UART_STATUS_TX_TRIGGER))
		dmb();

	write32(data, base + UART_REG_TX_FIFO);
}

uint32_t uart_read_fifo_data_available(int bus)
{
	return read32(uart_bases[bus] + UART_REG_FIFO_LEVEL) &
	       UART_FIFO_LEVEL_RX_MASK;
}

uint32_t uart_read(int bus)
{
	uint32_t result;

	void *base = uart_bases[bus];

	while (!(read32(base + UART_REG_FIFO_LEVEL) & UART_FIFO_LEVEL_RX_MASK))
		dmb();

	result = read32(base + UART_REG_RX_FIFO);
	write32(UART_INT_ALL, base + UART_REG_INT_CLEAR);

	return result;
}

void uart_putc(int bus, char c)
{
	uart_write(bus, c);

	if (c == '\n')
		uart_write(bus, '\r');
}

void uart_print(int bus, const char *str)
{
	while (*str)
		uart_putc(bus, *str++);
}

void uart_puts(int bus, const char *str)
{
	uart_print(bus, str);
	uart_putc(bus, '\n');
}

void uart_printf(int bus, const char *s, ...)
{
	char buf[256];
	va_list argptr;

	va_start(argptr, s);
	vsnprintf(buf, sizeof(buf), s, argptr);
	va_end(argptr);

	uart_print(bus, buf);
}
