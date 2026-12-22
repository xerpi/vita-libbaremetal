/* SPDX-License-Identifier: MIT */
#include <stdarg.h>
#include <stdio.h>
#include "cdc_acm.h"
#include "libc.h"
#include "timer.h"
#include "utils.h"

/* USB Communications Class 1.2 and its PSTN subclass 1.2 */
#define USB_CLASS_COMM	     0x02
#define USB_CLASS_CDC_DATA   0x0A
#define USB_CDC_SUBCLASS_ACM 0x02
#define USB_CDC_PROTO_NONE   0x00

#define USB_DT_CS_INTERFACE	     0x24
#define USB_CDC_HEADER_TYPE	     0x00
#define USB_CDC_CALL_MANAGEMENT_TYPE 0x01
#define USB_CDC_ACM_TYPE	     0x02
#define USB_CDC_UNION_TYPE	     0x06
#define USB_CDC_CAP_LINE 0x02 /* Line coding and control line state */

#define USB_CDC_REQ_SET_LINE_CODING	   0x20
#define USB_CDC_REQ_GET_LINE_CODING	   0x21
#define USB_CDC_REQ_SET_CONTROL_LINE_STATE 0x22
#define USB_CDC_REQ_SEND_BREAK		   0x23
#define USB_CDC_LINE_CODING_SIZE	   7
#define USB_CDC_NOTIFY_SERIAL_STATE	   0x20

#define CDC_ACM_INTERFACE_COMM 0
#define CDC_ACM_INTERFACE_DATA 1
#define CDC_ACM_NOTIFY_SIZE    16
#define CDC_ACM_MAX_PACKET_FS  64
#define CDC_ACM_MAX_PACKET_HS  512

/* Class specific interface descriptors of the communications interface */
struct [[gnu::packed]] usb_cdc_header_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint8_t descriptor_subtype;
	uint16_t bcd_cdc;
};

struct [[gnu::packed]] usb_cdc_call_management_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint8_t descriptor_subtype;
	uint8_t capabilities;
	uint8_t data_interface;
};

struct [[gnu::packed]] usb_cdc_acm_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint8_t descriptor_subtype;
	uint8_t capabilities;
};

struct [[gnu::packed]] usb_cdc_union_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint8_t descriptor_subtype;
	uint8_t control_interface;
	uint8_t subordinate_interface;
};

/* The whole configuration, in the order the host reads it */
struct [[gnu::packed]] cdc_acm_config {
	struct usb_config_descriptor config;
	struct usb_interface_descriptor comm;
	struct usb_cdc_header_descriptor header;
	struct usb_cdc_call_management_descriptor call_management;
	struct usb_cdc_acm_descriptor acm;
	struct usb_cdc_union_descriptor cdc_union;
	struct usb_endpoint_descriptor notify;
	struct usb_interface_descriptor data;
	struct usb_endpoint_descriptor data_in;
	struct usb_endpoint_descriptor data_out;
};

/* String descriptor indexes, the strings table starts at 1 */
enum {
	CDC_ACM_STRING_MANUFACTURER = 1,
	CDC_ACM_STRING_PRODUCT,
	CDC_ACM_STRING_SERIAL,
};

static const struct usb_device_descriptor cdc_acm_device = {
	.length = sizeof(struct usb_device_descriptor),
	.descriptor_type = USB_DT_DEVICE,
	.bcd_usb = 0x0200, /* USB 2.0 */
	.device_class = USB_CLASS_COMM,
	.max_packet_size0 = UDC_EP0_MAX_PACKET,
	.vendor_id = CDC_ACM_VENDOR_ID,
	.product_id = CDC_ACM_PRODUCT_ID,
	.bcd_device = 0x0100, /* Release 1.0 */
	.manufacturer_string = CDC_ACM_STRING_MANUFACTURER,
	.product_string = CDC_ACM_STRING_PRODUCT,
	.serial_string = CDC_ACM_STRING_SERIAL,
	.num_configurations = 1,
};

static const struct usb_qualifier_descriptor cdc_acm_qualifier = {
	.length = sizeof(struct usb_qualifier_descriptor),
	.descriptor_type = USB_DT_DEVICE_QUALIFIER,
	.bcd_usb = 0x0200,
	.device_class = USB_CLASS_COMM,
	.max_packet_size0 = UDC_EP0_MAX_PACKET,
	.num_configurations = 1,
};

/* The configuration, with interval and max packet size for each speed */
#define CDC_ACM_CONFIG(notify_interval, max_packet) \
	{                                                                     \
		.config = {                                                   \
			.length = sizeof(struct usb_config_descriptor),       \
			.descriptor_type = USB_DT_CONFIG,                     \
			.total_length = sizeof(struct cdc_acm_config),        \
			.num_interfaces = 2,                                  \
			.configuration_value = 1,                             \
			.attributes = USB_CONFIG_ATT_ONE |                    \
				      USB_CONFIG_ATT_SELFPOWER,               \
			.max_power = 50, /* 100 mA */                         \
		},                                                            \
		.comm = {                                                     \
			.length = sizeof(struct usb_interface_descriptor),    \
			.descriptor_type = USB_DT_INTERFACE,                  \
			.interface_number = CDC_ACM_INTERFACE_COMM,           \
			.num_endpoints = 1,                                   \
			.interface_class = USB_CLASS_COMM,                    \
			.interface_subclass = USB_CDC_SUBCLASS_ACM,           \
			.interface_protocol = USB_CDC_PROTO_NONE,             \
		},                                                            \
		.header = {                                                   \
			.length = sizeof(struct usb_cdc_header_descriptor),   \
			.descriptor_type = USB_DT_CS_INTERFACE,               \
			.descriptor_subtype = USB_CDC_HEADER_TYPE,            \
			.bcd_cdc = 0x0120, /* CDC 1.2 */                      \
		},                                                            \
		.call_management = {                                          \
			.length = sizeof(                                     \
				struct usb_cdc_call_management_descriptor),   \
			.descriptor_type = USB_DT_CS_INTERFACE,               \
			.descriptor_subtype = USB_CDC_CALL_MANAGEMENT_TYPE,   \
			.data_interface = CDC_ACM_INTERFACE_DATA,             \
		},                                                            \
		.acm = {                                                      \
			.length = sizeof(struct usb_cdc_acm_descriptor),      \
			.descriptor_type = USB_DT_CS_INTERFACE,               \
			.descriptor_subtype = USB_CDC_ACM_TYPE,               \
			.capabilities = USB_CDC_CAP_LINE,                     \
		},                                                            \
		.cdc_union = {                                                \
			.length = sizeof(struct usb_cdc_union_descriptor),    \
			.descriptor_type = USB_DT_CS_INTERFACE,               \
			.descriptor_subtype = USB_CDC_UNION_TYPE,             \
			.control_interface = CDC_ACM_INTERFACE_COMM,          \
			.subordinate_interface = CDC_ACM_INTERFACE_DATA,      \
		},                                                            \
		.notify = {                                                   \
			.length = sizeof(struct usb_endpoint_descriptor),     \
			.descriptor_type = USB_DT_ENDPOINT,                   \
			.endpoint_address = CDC_ACM_EP_NOTIFY_IN,             \
			.attributes = USB_ENDPOINT_XFER_INT,                  \
			.max_packet_size = CDC_ACM_NOTIFY_SIZE,               \
			.interval = (notify_interval),                        \
		},                                                            \
		.data = {                                                     \
			.length = sizeof(struct usb_interface_descriptor),    \
			.descriptor_type = USB_DT_INTERFACE,                  \
			.interface_number = CDC_ACM_INTERFACE_DATA,           \
			.num_endpoints = 2,                                   \
			.interface_class = USB_CLASS_CDC_DATA,                \
		},                                                            \
		.data_in = {                                                  \
			.length = sizeof(struct usb_endpoint_descriptor),     \
			.descriptor_type = USB_DT_ENDPOINT,                   \
			.endpoint_address = CDC_ACM_EP_DATA_IN,               \
			.attributes = USB_ENDPOINT_XFER_BULK,                 \
			.max_packet_size = (max_packet),                      \
		},                                                            \
		.data_out = {                                                 \
			.length = sizeof(struct usb_endpoint_descriptor),     \
			.descriptor_type = USB_DT_ENDPOINT,                   \
			.endpoint_address = CDC_ACM_EP_DATA_OUT,              \
			.attributes = USB_ENDPOINT_XFER_BULK,                 \
			.max_packet_size = (max_packet),                      \
		},                                                            \
	}

/* 32 ms notification interval: frames at full speed, 2^(n-1) microframes at high */
static const struct cdc_acm_config cdc_acm_config_fs =
	CDC_ACM_CONFIG(32, CDC_ACM_MAX_PACKET_FS);
static const struct cdc_acm_config cdc_acm_config_hs =
	CDC_ACM_CONFIG(9, CDC_ACM_MAX_PACKET_HS);

static const char *const cdc_acm_strings[] = {
	[CDC_ACM_STRING_MANUFACTURER - 1] = "vita-libbaremetal",
	[CDC_ACM_STRING_PRODUCT - 1] = "Serial port",
	[CDC_ACM_STRING_SERIAL - 1] = "0",
};

static struct cdc_acm *cdc_acm_from_udc(const struct udc *udc)
{
	return udc->driver->priv;
}

/* The callback type lets a gadget act on the controller */
/* cppcheck-suppress constParameterCallback */
static int cdc_acm_setup(struct udc *udc, const struct usb_setup *setup,
			 uint8_t *buf, size_t size)
{
	struct cdc_acm *acm = cdc_acm_from_udc(udc);
	struct cdc_acm_line_coding *coding = &acm->line_coding;

	if ((setup->request_type & USB_TYPE_MASK) != USB_TYPE_CLASS ||
	    (setup->request_type & USB_RECIP_MASK) != USB_RECIP_INTERFACE ||
	    setup->index != CDC_ACM_INTERFACE_COMM) {
		return -1;
	}

	switch (setup->request) {
	case USB_CDC_REQ_SET_LINE_CODING:
		if (setup->length != USB_CDC_LINE_CODING_SIZE)
			return -1;
		coding->rate = le_u32_load(buf);
		coding->stop_bits = buf[4];
		coding->parity = buf[5];
		coding->data_bits = buf[6];
		return 0;
	case USB_CDC_REQ_GET_LINE_CODING:
		if (size < USB_CDC_LINE_CODING_SIZE)
			return -1;
		buf[0] = coding->rate & 0xFF;
		buf[1] = (coding->rate >> 8) & 0xFF;
		buf[2] = (coding->rate >> 16) & 0xFF;
		buf[3] = coding->rate >> 24;
		buf[4] = coding->stop_bits;
		buf[5] = coding->parity;
		buf[6] = coding->data_bits;
		return USB_CDC_LINE_CODING_SIZE;
	case USB_CDC_REQ_SET_CONTROL_LINE_STATE:
		acm->line_state = setup->value;
		return 0;
	case USB_CDC_REQ_SEND_BREAK:
		return 0;
	default:
		return -1;
	}
}

static void cdc_acm_drop_transfers(struct cdc_acm *acm)
{
	acm->rx_busy = false;
	acm->notify_busy = false;
	acm->serial_state = 0;
	acm->line_state = 0;
}

static int cdc_acm_set_config(struct udc *udc, uint8_t value)
{
	struct cdc_acm *acm = cdc_acm_from_udc(udc);
	const uint16_t max_packet = udc->speed == UDC_SPEED_HIGH
					    ? CDC_ACM_MAX_PACKET_HS
					    : CDC_ACM_MAX_PACKET_FS;

	cdc_acm_drop_transfers(acm);
	if (value == 0)
		return 0;

	if (udc_ep_enable(udc, CDC_ACM_EP_DATA_IN, USB_ENDPOINT_XFER_BULK,
			  max_packet, acm->transfer) < 0 ||
	    udc_ep_enable(udc, CDC_ACM_EP_DATA_OUT, USB_ENDPOINT_XFER_BULK,
			  max_packet, acm->transfer) < 0 ||
	    udc_ep_enable(udc, CDC_ACM_EP_NOTIFY_IN, USB_ENDPOINT_XFER_INT,
			  CDC_ACM_NOTIFY_SIZE, acm->transfer) < 0) {
		return -1;
	}

	return 0;
}

/* cppcheck-suppress constParameterCallback */
static void cdc_acm_reset(struct udc *udc)
{
	cdc_acm_drop_transfers(cdc_acm_from_udc(udc));
}

int cdc_acm_init(struct cdc_acm *acm, enum udc_bus bus,
		 enum udc_transfer transfer)
{
	memset(acm, 0, sizeof(*acm));
	acm->transfer = transfer;
	acm->line_coding.rate = 115200;
	acm->line_coding.data_bits = 8;

	acm->driver.device = &cdc_acm_device;
	acm->driver.qualifier = &cdc_acm_qualifier;
	acm->driver.config[0] = &cdc_acm_config_fs.config;
	acm->driver.config[1] = &cdc_acm_config_hs.config;
	acm->driver.strings = cdc_acm_strings;
	acm->driver.string_count = ARRAY_SIZE(cdc_acm_strings);
	acm->driver.setup = cdc_acm_setup;
	acm->driver.set_config = cdc_acm_set_config;
	acm->driver.reset = cdc_acm_reset;
	acm->driver.priv = acm;

	return udc_init(&acm->udc, bus, &acm->driver);
}

void cdc_acm_stop(struct cdc_acm *acm)
{
	udc_stop(&acm->udc);
}

bool cdc_acm_configured(const struct cdc_acm *acm)
{
	return acm->udc.state == UDC_STATE_CONFIGURED;
}

bool cdc_acm_open(const struct cdc_acm *acm)
{
	return cdc_acm_configured(acm) && (acm->line_state & CDC_ACM_LINE_DTR);
}

static void cdc_acm_rx(struct cdc_acm *acm)
{
	struct udc *udc = &acm->udc;

	if (acm->rx_busy) {
		const int ret = udc_ep_done(udc, CDC_ACM_EP_DATA_OUT);
		if (ret == UDC_ERROR_BUSY)
			return;
		acm->rx_busy = false;
		if (ret > 0) {
			acm->rx_length = ret;
			acm->rx_pos = 0;
			acm->rx_ready = true;
			acm->rx_received += ret;
		}
	}

	if (!acm->rx_ready && udc_ep_start(udc, CDC_ACM_EP_DATA_OUT, acm->rx,
					   sizeof(acm->rx)) == 0) {
		acm->rx_busy = true;
	}
}

/* Tell the host about the carrier when the port opens or closes */
static void cdc_acm_notify(struct cdc_acm *acm)
{
	struct udc *udc = &acm->udc;
	const uint16_t state =
		acm->line_state & CDC_ACM_LINE_DTR
			? CDC_ACM_SERIAL_STATE_DCD | CDC_ACM_SERIAL_STATE_DSR
			: 0;

	if (acm->notify_busy) {
		if (udc_ep_done(udc, CDC_ACM_EP_NOTIFY_IN) == UDC_ERROR_BUSY)
			return;
		acm->notify_busy = false;
	}
	if (state == acm->serial_state)
		return;

	acm->notify.header = (struct usb_setup){
		.request_type =
			USB_DIR_IN | USB_TYPE_CLASS | USB_RECIP_INTERFACE,
		.request = USB_CDC_NOTIFY_SERIAL_STATE,
		.value = 0,
		.index = CDC_ACM_INTERFACE_COMM,
		.length = sizeof(acm->notify.state),
	};
	acm->notify.state = state;
	if (udc_ep_start(udc, CDC_ACM_EP_NOTIFY_IN, &acm->notify,
			 sizeof(acm->notify)) == 0) {
		acm->notify_busy = true;
		acm->serial_state = state;
	}
}

void cdc_acm_poll(struct cdc_acm *acm)
{
	udc_poll(&acm->udc);
	if (!cdc_acm_configured(acm))
		return;

	cdc_acm_notify(acm);
	cdc_acm_rx(acm);
}

/*
 * One IN transfer of the bytes in tx_chunk, polled until it is done or the
 * write that started at start ran out of time. A transfer that times out is
 * aborted, so that the next one can fill tx_chunk again.
 */
static bool cdc_acm_send_chunk(struct cdc_acm *acm, uint32_t n, uint32_t start,
			       uint32_t timeout_us)
{
	struct udc *udc = &acm->udc;
	int ret;

	/* A halted or suspended endpoint takes no transfer until it is back */
	while (udc_ep_start(udc, CDC_ACM_EP_DATA_IN, acm->tx_chunk, n) != 0) {
		if (!cdc_acm_configured(acm) ||
		    timer_get_us() - start > timeout_us) {
			return false;
		}
		cdc_acm_poll(acm);
	}

	while ((ret = udc_ep_done(udc, CDC_ACM_EP_DATA_IN)) == UDC_ERROR_BUSY) {
		if (timer_get_us() - start > timeout_us) {
			udc_ep_abort(udc, CDC_ACM_EP_DATA_IN);
			return false;
		}
		cdc_acm_poll(acm);
	}

	return ret >= 0;
}

size_t cdc_acm_write(struct cdc_acm *acm, const void *data, size_t size,
		     uint32_t timeout_us)
{
	const uint32_t start = timer_get_us();
	const uint8_t *bytes = data;
	size_t sent = 0;

	while (sent < size && cdc_acm_configured(acm)) {
		uint32_t n = size - sent;

		n = min(n, CDC_ACM_TX_SIZE);
		/*
		 * A write that fills its last packet ends with a zero length
		 * one, or the host waits for more (USB 2.0 section 5.8.3)
		 */
		udc_ep_set_zlp(&acm->udc, CDC_ACM_EP_DATA_IN, sent + n == size);
		memcpy(acm->tx_chunk, bytes + sent, n);
		if (!cdc_acm_send_chunk(acm, n, start, timeout_us))
			break;
		sent += n;
	}
	acm->tx_sent += sent;
	acm->tx_dropped += size - sent;

	return sent;
}

size_t cdc_acm_read(struct cdc_acm *acm, void *buf, size_t size)
{
	uint8_t *bytes = buf;
	size_t n = 0;

	if (!acm->rx_ready)
		return 0;

	while (n < size && acm->rx_pos < acm->rx_length)
		bytes[n++] = acm->rx[acm->rx_pos++];
	if (acm->rx_pos == acm->rx_length)
		acm->rx_ready = false;

	return n;
}

int cdc_acm_printf(struct cdc_acm *acm, uint32_t timeout_us, const char *fmt,
		   ...)
{
	char buf[256];
	va_list ap;
	int len;

	va_start(ap, fmt);
	len = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);

	if (len < 0)
		return len;
	return cdc_acm_write(acm, buf, min((size_t)len, sizeof(buf) - 1),
			     timeout_us);
}
