/* SPDX-License-Identifier: MIT */
#include <baremetal/log.h>
#include "sample_log.h"

#define SAMPLE_LOG_UART_BUS 0

struct log sample_log;

static struct log_uart sample_log_uart;

void sample_log_init(void)
{
	log_init(&sample_log);
	log_uart_init(&sample_log_uart, SAMPLE_LOG_UART_BUS);
	log_add_backend(&sample_log, &sample_log_uart.backend);
}
