/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include <baremetal/syscon.h>
#include <baremetal/uart.h>
#include "sample_log.h"
#include "uart_cmd.h"

#define UART_CMD_EXIT	     "exit"
#define UART_CMD_TIME	     "time "
/* Twelve digits reach far past what the clock base can hold */
#define UART_CMD_TIME_DIGITS 12

/* Set the clock from the Unix time in seconds after UART_CMD_TIME */
static void set_time(const char *digits, size_t len)
{
	uint64_t secs = 0;

	if (!len || len > UART_CMD_TIME_DIGITS) {
		LOG("Bad time on the UART line\n");
		return;
	}
	for (size_t i = 0; i < len; i++) {
		if (digits[i] < '0' || digits[i] > '9') {
			LOG("Bad time on the UART line\n");
			return;
		}
		secs = secs * 10 + (digits[i] - '0');
	}

	if (syscon_rtc_set_time(secs * 1000000 + SYSCON_RTC_UNIX_EPOCH_US) < 0)
		LOG("Setting the clock failed\n");
	else
		LOG("Clock set to %llu\n", (unsigned long long)secs);
}

/* Run a whole line, true for the exit line */
static bool run_line(const char *line, size_t len)
{
	const size_t time_len = strlen(UART_CMD_TIME);

	if (len == strlen(UART_CMD_EXIT) &&
	    memcmp(line, UART_CMD_EXIT, len) == 0) {
		LOG("Exit line on the UART\n");
		return true;
	}
	if (len >= time_len && memcmp(line, UART_CMD_TIME, time_len) == 0)
		set_time(&line[time_len], len - time_len);
	return false;
}

bool uart_cmd_poll(struct uart_cmd *cmd)
{
	while (uart_read_fifo_data_available(SAMPLE_LOG_UART_BUS)) {
		const char c = uart_read(SAMPLE_LOG_UART_BUS);
		const size_t len = cmd->len;

		if (c != '\r' && c != '\n') {
			if (cmd->len < sizeof(cmd->line))
				cmd->line[cmd->len++] = c;
			continue;
		}

		cmd->len = 0;
		if (run_line(cmd->line, len))
			return true;
	}
	return false;
}
