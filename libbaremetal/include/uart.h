/* SPDX-License-Identifier: MIT */
#ifndef UART_H
#define UART_H

#include <stdint.h>

/*
 * 8 data bits, no parity, one stop bit, no flow control. Returns -1 for a baud
 * rate that is not in the table of uart.c. The gate has to be open already.
 */
[[nodiscard]] int uart_init(int bus, uint32_t baudrate);
/* Wait until everything is sent */
void uart_wait_ready(int bus);
/* Waits while the TX FIFO holds 16 bytes or more */
void uart_write(int bus, uint32_t data);
/* Bytes in the RX FIFO, 0 to 32 */
uint32_t uart_read_fifo_data_available(int bus);
/* Waits for a byte. Bits 8 to 10 tell about errors, 0 for a good byte */
uint32_t uart_read(int bus);
void uart_putc(int bus, char c);
void uart_print(int bus, const char *str);
void uart_puts(int bus, const char *str);
[[gnu::format(printf, 2, 3)]] void uart_printf(int bus, const char *s, ...);

#endif
