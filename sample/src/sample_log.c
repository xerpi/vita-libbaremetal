/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <stdio.h>
#include <baremetal/cdc_acm.h>
#include <baremetal/log.h>
#include <baremetal/sysroot.h>
#include "sample_log.h"

#define SAMPLE_LOG_UART_BUS 0
/* How long sample_log_stop() waits for an open port to take the log */
#define SAMPLE_LOG_FLUSH_US 500000

struct log sample_log;

static struct log_uart sample_log_uart;
static struct cdc_acm sample_usb;
static struct log_cdc_acm sample_log_usb;
static bool sample_usb_on;

void sample_log_init(void)
{
	log_init(&sample_log);
	log_uart_init(&sample_log_uart, SAMPLE_LOG_UART_BUS);
	log_add_backend(&sample_log, &sample_log_uart.backend);
}

void sample_log_init_usb(void)
{
	if (sysroot_model_is_dolce())
		return;
	if (cdc_acm_init(&sample_usb, UDC_BUS_2, UDC_TRANSFER_DMA) != 0)
		return;

	log_cdc_acm_init(&sample_log_usb, &sample_usb, SAMPLE_LOG_FLUSH_US);
	log_add_backend(&sample_log, &sample_log_usb.backend);
	sample_usb_on = true;
}

void sample_log_stop(void)
{
	log_flush(&sample_log);
	if (!sample_usb_on)
		return;

	log_remove_backend(&sample_log, &sample_log_usb.backend);
	cdc_acm_stop(&sample_usb);
	sample_usb_on = false;
}

const char *sample_log_usb_state(void)
{
	if (!sample_usb_on)
		return sysroot_model_is_dolce() ? "none on the PSTV" : "off";
	if (cdc_acm_open(&sample_usb))
		return "open";

	switch (sample_usb.udc.state) {
	case UDC_STATE_DETACHED:
		return "unplugged";
	case UDC_STATE_CHARGER:
		return "charger, no host";
	case UDC_STATE_CONFIGURED:
		return "plugged, port closed";
	default:
		return "plugged, enumerating";
	}
}

void sample_log_usb_stats(char *buf, size_t size)
{
	const struct udc_stats *stats = &sample_usb.udc.stats;
	int len;

	if (!sample_usb_on) {
		buf[0] = 0;
		return;
	}
	len = snprintf(buf, size,
		       "sent %" PRIu32 ", queued %" PRIu32 ", lost %" PRIu32,
		       sample_usb.tx_sent,
		       sample_usb.tx_head - sample_usb.tx_tail,
		       sample_usb.tx_dropped);
	/* The errors, only once there are some */
	if (len < (int)size && (stats->stalls || stats->timeouts)) {
		snprintf(&buf[len], size - len,
			 ", stalls %" PRIu32 " timeouts %" PRIu32,
			 stats->stalls, stats->timeouts);
	}
}
