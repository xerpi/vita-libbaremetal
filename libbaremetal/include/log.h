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

/* A UART, a carriage return follows each newline */
struct log_uart {
	struct log_backend backend;
	int bus;
};

/* After uart_init() on the bus */
void log_uart_init(struct log_uart *uart, int bus);

#endif
