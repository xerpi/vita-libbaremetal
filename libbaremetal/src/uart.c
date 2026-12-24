/* SPDX-License-Identifier: MIT */
#include <stdarg.h>
#include <stdio.h>
#include "uart.h"
#include "utils.h"

#define UART0_BASE ((void *)0xE2030000)
#define UART1_BASE ((void *)0xE2040000)
#define UART2_BASE ((void *)0xE2050000)
#define UART3_BASE ((void *)0xE2060000)
#define UART4_BASE ((void *)0xE2070000)
#define UART5_BASE ((void *)0xE2080000)
#define UART6_BASE ((void *)0xE2090000)

#define UARTCLKGEN_BASE ((void *)0xE3105000)

/* Clock generator, one register per bus */
#define UARTCLKGEN_REG(bus) (4 * (bus))

#define UART_REG_ENABLE	       0x04
#define UART_REG_CONTROL       0x10
#define UART_REG_MODE	       0x20
#define UART_REG_STATUS	       0x28
#define UART_REG_FLOW_CONTROL  0x30
#define UART_REG_IRQ_CONFIG    0x40
#define UART_REG_IRQ_MASK      0x50
#define UART_REG_STATUS_CLEAR  0x54
#define UART_REG_FIFO_CONFIG   0x60
#define UART_REG_FIFO_CONTROL  0x64
#define UART_REG_RX_FIFO_LEVEL 0x68
#define UART_REG_TX_FIFO       0x70
#define UART_REG_RX_FIFO       0x78

#define UART_STATUS_TX_READY BIT(8)
#define UART_STATUS_READY    BIT(9)

#define UART_RX_FIFO_LEVEL_MASK 0x3F

#define UART_STATUS_CLEAR_ALL 0x77F

/* The setup uart_init() writes, the bits of these values have no names yet */
#define UART_MODE_INIT	       3
#define UART_CONTROL_INIT      1
#define UART_FIFO_CONFIG_INIT  0x303
#define UART_FIFO_CONTROL_INIT 0x10001

#define UART_ENABLE_ON 1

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

	write32(0, base + UART_REG_ENABLE);

	write32(value, UARTCLKGEN_BASE + UARTCLKGEN_REG(bus));

	write32(UART_MODE_INIT, base + UART_REG_MODE);
	write32(UART_CONTROL_INIT, base + UART_REG_CONTROL);
	write32(0, base + UART_REG_FLOW_CONTROL);
	write32(UART_FIFO_CONFIG_INIT, base + UART_REG_FIFO_CONFIG);
	write32(0, base + UART_REG_IRQ_CONFIG);
	write32(0, base + UART_REG_IRQ_MASK);
	write32(UART_FIFO_CONTROL_INIT, base + UART_REG_FIFO_CONTROL);

	write32(UART_ENABLE_ON, base + UART_REG_ENABLE);

	uart_wait_ready(bus);

	return 0;
}

void uart_wait_ready(int bus)
{
	const void *base = uart_bases[bus];

	while (!(read32(base + UART_REG_STATUS) & UART_STATUS_READY))
		dmb();
}

void uart_write(int bus, uint32_t data)
{
	void *base = uart_bases[bus];

	while (!(read32(base + UART_REG_STATUS) & UART_STATUS_TX_READY))
		dmb();

	write32(data, base + UART_REG_TX_FIFO);
}

uint32_t uart_read_fifo_data_available(int bus)
{
	return read32(uart_bases[bus] + UART_REG_RX_FIFO_LEVEL) &
	       UART_RX_FIFO_LEVEL_MASK;
}

uint32_t uart_read(int bus)
{
	uint32_t result;

	void *base = uart_bases[bus];

	while (!(read32(base + UART_REG_RX_FIFO_LEVEL) &
		 UART_RX_FIFO_LEVEL_MASK)) {
		dmb();
	}

	result = read32(base + UART_REG_RX_FIFO);
	write32(UART_STATUS_CLEAR_ALL, base + UART_REG_STATUS_CLEAR);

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
