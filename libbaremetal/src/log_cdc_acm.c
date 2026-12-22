/* SPDX-License-Identifier: MIT */
#include "cdc_acm.h"
#include "log.h"
#include "utils.h"

/* Twice a log message, enough for one with a line end on every byte */
#define LOG_CDC_ACM_BUF_SIZE 512

static void log_cdc_acm_write(struct log_backend *backend, const char *buf,
			      size_t len)
{
	const struct log_cdc_acm *usb =
		container_of(backend, struct log_cdc_acm, backend);
	char out[LOG_CDC_ACM_BUF_SIZE];
	size_t n = 0;

	/* No terminal reads it, drop it rather than wait */
	if (!cdc_acm_open(usb->acm))
		return;

	/* Terminals want \r\n, in as few transfers as fit */
	for (size_t i = 0; i < len; i++) {
		if (n > sizeof(out) - 2) {
			const size_t sent = cdc_acm_write(usb->acm, out, n,
							  usb->timeout_us);

			/* A host that missed part would miss the rest */
			if (sent < n)
				return;
			n = 0;
		}
		if (buf[i] == '\n')
			out[n++] = '\r';
		out[n++] = buf[i];
	}
	cdc_acm_write(usb->acm, out, n, usb->timeout_us);
}

static void log_cdc_acm_poll(struct log_backend *backend)
{
	const struct log_cdc_acm *usb =
		container_of(backend, struct log_cdc_acm, backend);

	cdc_acm_poll(usb->acm);
}

void log_cdc_acm_init(struct log_cdc_acm *usb, struct cdc_acm *acm,
		      uint32_t timeout_us)
{
	usb->backend = (struct log_backend){
		.write = log_cdc_acm_write,
		.poll = log_cdc_acm_poll,
	};
	usb->acm = acm;
	usb->timeout_us = timeout_us;
}
