/* SPDX-License-Identifier: MIT */
#ifndef SAMPLE_LOG_H
#define SAMPLE_LOG_H

#include <baremetal/log.h>

/*
 * The sample's log, on UART 0
 */
extern struct log sample_log;

/* After uart_init() on UART 0 */
void sample_log_init(void);
#define LOG(...)   log_printf(&sample_log, __VA_ARGS__)
#define LOG_HEX(x) LOG("0x%08X\n", x)

static inline void LOG_BUFFER(const char *name, const void *buff, int size)
{
	int i;

	LOG("%s", name);
	for (i = 0; i < size; i++)
		LOG(" %02X", ((unsigned char *)buff)[i]);
	LOG("\n");
}

#endif
