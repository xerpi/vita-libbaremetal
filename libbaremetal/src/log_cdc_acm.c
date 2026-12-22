/* SPDX-License-Identifier: MIT */
#include "cdc_acm.h"
#include "log.h"
#include "utils.h"

static void log_cdc_acm_write(struct log_backend *backend, const char *buf,
			      size_t len)
{
	const struct log_cdc_acm *usb =
		container_of(backend, struct log_cdc_acm, backend);
	size_t start = 0;

	/* No terminal reads it, drop it rather than fill the ring */
	if (!cdc_acm_open(usb->acm))
		return;

	for (size_t i = 0; i < len; i++) {
		if (buf[i] != '\n')
			continue;
		cdc_acm_write(usb->acm, &buf[start], i - start);
		cdc_acm_write(usb->acm, "\r\n", 2);
		start = i + 1;
	}
	cdc_acm_write(usb->acm, &buf[start], len - start);
}

static void log_cdc_acm_poll(struct log_backend *backend)
{
	const struct log_cdc_acm *usb =
		container_of(backend, struct log_cdc_acm, backend);

	cdc_acm_poll(usb->acm);
}

static void log_cdc_acm_flush(struct log_backend *backend)
{
	const struct log_cdc_acm *usb =
		container_of(backend, struct log_cdc_acm, backend);

	if (cdc_acm_open(usb->acm))
		cdc_acm_flush(usb->acm, usb->flush_us);
}

void log_cdc_acm_init(struct log_cdc_acm *usb, struct cdc_acm *acm,
		      uint32_t flush_us)
{
	usb->backend = (struct log_backend){
		.write = log_cdc_acm_write,
		.poll = log_cdc_acm_poll,
		.flush = log_cdc_acm_flush,
	};
	usb->acm = acm;
	usb->flush_us = flush_us;
}
