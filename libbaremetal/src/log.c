/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include "log.h"

/* The longest message log_printf() formats, longer ones are cut */
#define LOG_MESSAGE_SIZE 256

void log_init(struct log *log)
{
	log->backends = nullptr;
}

void log_add_backend(struct log *log, struct log_backend *backend)
{
	backend->next = log->backends;
	log->backends = backend;
}

void log_remove_backend(struct log *log, struct log_backend *backend)
{
	for (struct log_backend **link = &log->backends; *link;
	     link = &(*link)->next) {
		if (*link == backend) {
			*link = backend->next;
			backend->next = nullptr;
			return;
		}
	}
}

void log_write(struct log *log, const char *buf, size_t len)
{
	for (struct log_backend *backend = log->backends; backend;
	     backend = backend->next) {
		backend->write(backend, buf, len);
	}
}

void log_vprintf(struct log *log, const char *fmt, va_list args)
{
	char buf[LOG_MESSAGE_SIZE];
	const int len = vsnprintf(buf, sizeof(buf), fmt, args);

	if (len <= 0)
		return;
	log_write(log, buf,
		  (size_t)len < sizeof(buf) ? (size_t)len : sizeof(buf) - 1);
}

void log_printf(struct log *log, const char *fmt, ...)
{
	va_list args;

	va_start(args, fmt);
	log_vprintf(log, fmt, args);
	va_end(args);
}

void log_poll(struct log *log)
{
	for (struct log_backend *backend = log->backends; backend;
	     backend = backend->next) {
		if (backend->poll)
			backend->poll(backend);
	}
}

void log_flush(struct log *log)
{
	for (struct log_backend *backend = log->backends; backend;
	     backend = backend->next) {
		if (backend->flush)
			backend->flush(backend);
	}
}
