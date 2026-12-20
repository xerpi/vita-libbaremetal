/* SPDX-License-Identifier: MIT */
#include "log.h"
#include "uart.h"
#include "utils.h"

static void log_uart_write(struct log_backend *backend, const char *buf,
			   size_t len)
{
	const struct log_uart *uart =
		container_of(backend, struct log_uart, backend);

	for (size_t i = 0; i < len; i++)
		uart_putc(uart->bus, buf[i]);
}

void log_uart_init(struct log_uart *uart, int bus)
{
	uart->backend = (struct log_backend){ .write = log_uart_write };
	uart->bus = bus;
}
