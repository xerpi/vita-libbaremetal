/* SPDX-License-Identifier: MIT */
#ifndef SAMPLE_LOG_H
#define SAMPLE_LOG_H

#include <stddef.h>
#include <baremetal/log.h>

/*
 * The sample's log: UART 0, and on the handhelds also a USB serial port on
 * the multi connector while a terminal has it open. The PSTV has no USB
 * device port, its log stays on the UART.
 */
extern struct log sample_log;

#define SAMPLE_LOG_UART_BUS  0
#define SAMPLE_LOG_UART_BAUD 115200

/* The units sizes and clocks are printed in */
#define SECTORS_PER_MIB (1024 * 1024 / 512)
#define HZ_PER_MHZ	1000000

/* After uart_init() on UART 0 */
void sample_log_init(void);
/* After syscon_init(), adds the USB serial port where there is one */
void sample_log_init_usb(void);
/* Run the log backends and read what the host sends, call it often */
void sample_log_poll(void);
/* Send what is queued to an open port, then take the port off the bus */
void sample_log_stop(void);
/* The state of the USB serial port, for the screen */
const char *sample_log_usb_state(void);
/* The counters of the USB serial port, for the screen */
void sample_log_usb_stats(char *buf, size_t size);
/* The last line the host sent to the USB serial port, for the screen */
const char *sample_log_usb_input(void);

#define LOG(...) log_printf(&sample_log, __VA_ARGS__)

static inline void LOG_BUFFER(const char *name, const void *buff, int size)
{
	int i;

	LOG("%s", name);
	for (i = 0; i < size; i++)
		LOG(" %02X", ((unsigned char *)buff)[i]);
	LOG("\n");
}

#endif
