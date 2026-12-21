/* SPDX-License-Identifier: MIT */
#ifndef UART_CMD_H
#define UART_CMD_H

#include <stddef.h>

/* The line coming in on the log UART, cut at its size */
struct uart_cmd {
	char line[24];
	size_t len;
};

/*
 * Run the lines that came in on the log UART. A line of "exit" returns true,
 * to exit as holding Power does, for a console nobody is at. A whole line, so
 * that noise on an unconnected RX pin does not exit. A line of "time " and
 * the Unix time in seconds sets the clock.
 */
bool uart_cmd_poll(struct uart_cmd *cmd);

#endif
