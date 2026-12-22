/* SPDX-License-Identifier: MIT */
#ifndef CDC_ACM_H
#define CDC_ACM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "udc.h"

/*
 * A USB serial port, CDC ACM (USB Communications Class 1.2, PSTN 1.2), on
 * the device controller. The host sees a modem without AT commands, for
 * example /dev/ttyACM0 on Linux. Written bytes wait in a ring until the
 * host reads them, cdc_acm_poll() moves them.
 */

/* A power of two, it holds a boot log until a terminal opens the port */
#define CDC_ACM_TX_RING_SIZE 32768
#define CDC_ACM_TX_CHUNK     2048 /* Most bytes in one IN transfer */
#define CDC_ACM_RX_SIZE	     512

/* pid.codes test IDs, for private use */
#define CDC_ACM_VENDOR_ID  0x1209
#define CDC_ACM_PRODUCT_ID 0x0001

/* The endpoints, the odd ones IN and the even ones OUT */
#define CDC_ACM_EP_DATA_IN   (USB_DIR_IN | 1)
#define CDC_ACM_EP_DATA_OUT  2
#define CDC_ACM_EP_NOTIFY_IN (USB_DIR_IN | 3)

/* SET_CONTROL_LINE_STATE bits */
#define CDC_ACM_LINE_DTR 0x01 /* The host has the port open */
#define CDC_ACM_LINE_RTS 0x02

/* SERIAL_STATE bits */
#define CDC_ACM_SERIAL_STATE_DCD 0x01
#define CDC_ACM_SERIAL_STATE_DSR 0x02

/*
 * SERIAL_STATE notification: a header laid out like a setup packet, then the
 * state bits. Little endian on the wire, like the CPU.
 */
struct cdc_acm_serial_state {
	struct usb_setup header;
	uint16_t state;
};
static_assert(sizeof(struct cdc_acm_serial_state) == 10);

/* The line coding the host sets, it does not change how bytes move */
struct cdc_acm_line_coding {
	uint32_t rate;
	uint8_t stop_bits; /* 0: 1, 1: 1.5, 2: 2 */
	uint8_t parity;	   /* 0: none, 1: odd, 2: even, 3: mark, 4: space */
	uint8_t data_bits;
};

struct cdc_acm {
	struct udc udc;
	struct udc_driver driver;
	enum udc_transfer transfer;
	struct cdc_acm_line_coding line_coding;
	uint16_t line_state;
	/* Bytes written and not sent yet, head and tail count up */
	uint32_t tx_head;
	uint32_t tx_tail;
	uint32_t tx_dropped; /* Bytes lost to a full ring */
	uint32_t tx_sent;
	uint32_t tx_pending; /* Bytes in the transfer in flight */
	uint32_t rx_received;
	/* Received bytes not read yet */
	uint32_t rx_length;
	uint32_t rx_pos;
	/* The SERIAL_STATE the host was told, carrier once the port is open */
	uint16_t serial_state;
	bool notify_busy;
	bool rx_busy;  /* An OUT transfer is waiting for the host */
	bool rx_ready; /* The last OUT transfer has data in rx */
	uint8_t tx_ring[CDC_ACM_TX_RING_SIZE];
	alignas(64) uint8_t tx_chunk[CDC_ACM_TX_CHUNK];
	alignas(64) uint8_t rx[CDC_ACM_RX_SIZE];
	alignas(16) struct cdc_acm_serial_state notify;
};

/*
 * Set the serial port up on a bus, see udc_init(). transfer says how the
 * data endpoints move their bytes.
 */
int cdc_acm_init(struct cdc_acm *acm, enum udc_bus bus,
		 enum udc_transfer transfer);
void cdc_acm_stop(struct cdc_acm *acm);
/* Run the controller and move the bytes, call it often */
void cdc_acm_poll(struct cdc_acm *acm);

/* True once the host has configured the device */
bool cdc_acm_configured(const struct cdc_acm *acm);
/* True while a terminal on the host has the port open */
bool cdc_acm_open(const struct cdc_acm *acm);

/*
 * Queue bytes for the host, without waiting. Returns how many fit in the
 * ring, the rest is dropped.
 */
size_t cdc_acm_write(struct cdc_acm *acm, const void *data, size_t size);
/* Poll until the queued bytes went out, false on a timeout */
bool cdc_acm_flush(struct cdc_acm *acm, uint32_t timeout_us);
/* Read what the host sent, without waiting. Returns the bytes read. */
size_t cdc_acm_read(struct cdc_acm *acm, void *buf, size_t size);

[[gnu::format(printf, 2, 3)]] int cdc_acm_printf(struct cdc_acm *acm,
						 const char *fmt, ...);

#endif
