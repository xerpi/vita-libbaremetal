/* SPDX-License-Identifier: MIT */
#ifndef LOG_H
#define LOG_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

/*
 * A log that sends each message to every backend added to it. The caller
 * owns the log and its backends, a backend is usually a member of a struct
 * that also holds what it writes to.
 */
struct log_backend {
	/* Take the bytes of a message, a newline is a single '\n' */
	void (*write)(struct log_backend *backend, const char *buf, size_t len);
	/* Optional, run the backend from log_poll() */
	void (*poll)(struct log_backend *backend);
	/* Optional, wait until what is queued went out, from log_flush() */
	void (*flush)(struct log_backend *backend);
	struct log_backend *next;
};

struct log {
	struct log_backend *backends;
};

/* A UART, a carriage return follows each newline */
struct log_uart {
	struct log_backend backend;
	int bus;
};

/*
 * A USB serial port, a carriage return comes before each newline. The bytes
 * wait in its ring until a host opens the port, the newest are dropped when
 * it is full. log_poll() runs the port, plugging and unplugging included.
 */
struct cdc_acm;

struct log_cdc_acm {
	struct log_backend backend;
	struct cdc_acm *acm;
	uint32_t timeout_us; /* How long a message may wait for the host */
};

void log_init(struct log *log);
void log_add_backend(struct log *log, struct log_backend *backend);
void log_remove_backend(struct log *log, struct log_backend *backend);

void log_write(struct log *log, const char *buf, size_t len);
[[gnu::format(printf, 2, 0)]] void log_vprintf(struct log *log, const char *fmt,
					       va_list args);
[[gnu::format(printf, 2, 3)]] void log_printf(struct log *log, const char *fmt,
					      ...);

/* Run the backends that need it, call it often */
void log_poll(struct log *log);
void log_flush(struct log *log);

/* After uart_init() on the bus */
void log_uart_init(struct log_uart *uart, int bus);

/*
 * After cdc_acm_init(), the caller stops the port. The log goes to the port
 * while a terminal has it open, what comes before is dropped.
 */
void log_cdc_acm_init(struct log_cdc_acm *usb, struct cdc_acm *acm,
		      uint32_t timeout_us);

#endif
