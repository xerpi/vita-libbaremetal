/* SPDX-License-Identifier: MIT */
#include "usb_device.h"
#include "libc.h"
#include "timer.h"
#include "utils.h"

/* USB 2.0 section 9.2.6.3, the time a device has to take its address */
#define USB_SET_ADDRESS_RECOVERY_MS 2
/* A request without data has 50 ms, one with data 500 ms, section 9.2.6.4 */
#define USB_REQUEST_TIMEOUT_US	    500000
/* The length, the type, then UTF-16LE characters */
#define USB_STRING_HEADER_SIZE	    2

/* The packet size of endpoint 0 that every device takes, section 5.5.3 */
static uint8_t usb_device_first_max_packet(enum usb_speed speed)
{
	return speed == USB_SPEED_HIGH ? USB_MAX_PACKET_SIZE0_HS
				       : USB_MIN_PACKET_SIZE0;
}

static int usb_device_open_control(struct usb_device *dev, uint8_t address,
				   uint8_t max_packet)
{
	dev->address = address;
	return usb_pipe_open(dev->bus, &dev->control, address, 0,
			     USB_ENDPOINT_XFER_CONTROL, max_packet, 0);
}

/* Read the first size bytes of the device descriptor into the buffer */
static int usb_device_read_descriptor(struct usb_device *dev, uint16_t size)
{
	const int ret =
		usb_device_request(dev, USB_DIR_IN, USB_REQ_GET_DESCRIPTOR,
				   USB_DT_DEVICE << 8, 0, dev->buf, size);

	if (ret >= 0 && ret < size)
		return USB_ERROR_TRANSFER;
	return ret;
}

int usb_device_init(struct usb_device *dev, struct usb_bus *bus,
		    uint8_t address)
{
	uint8_t max_packet = usb_device_first_max_packet(bus->speed);
	int ret;

	if (address == 0)
		return USB_ERROR_ARGUMENT;

	memset(dev, 0, sizeof(*dev));
	dev->bus = bus;

	ret = usb_device_open_control(dev, 0, max_packet);
	if (ret < 0)
		return ret;
	/* A full speed device tells its packet size in the first 8 bytes */
	if (bus->speed == USB_SPEED_FULL) {
		ret = usb_device_read_descriptor(dev, USB_MIN_PACKET_SIZE0);
		max_packet = dev->buf[USB_DT_DEVICE_MAX_PACKET_SIZE0];
	}
	if (ret >= 0) {
		ret = usb_device_request(dev, 0, USB_REQ_SET_ADDRESS, address,
					 0, nullptr, 0);
	}
	usb_device_fini(dev);
	if (ret < 0)
		return ret;
	mdelay(USB_SET_ADDRESS_RECOVERY_MS);

	ret = usb_device_open_control(dev, address, max_packet);
	if (ret < 0)
		return ret;
	ret = usb_device_read_descriptor(dev, sizeof(dev->descriptor));
	if (ret < 0) {
		usb_device_fini(dev);
		return ret;
	}
	memcpy(&dev->descriptor, dev->buf, sizeof(dev->descriptor));

	return 0;
}

void usb_device_fini(struct usb_device *dev)
{
	usb_pipe_close(&dev->control);
}

int usb_device_request(struct usb_device *dev, uint8_t request_type,
		       uint8_t request, uint16_t value, uint16_t index,
		       void *buf, uint16_t size)
{
	const struct usb_setup setup = {
		.request_type = request_type,
		.request = request,
		.value = value,
		.index = index,
		.length = size,
	};

	return usb_pipe_control(&dev->control, &setup, buf,
				USB_REQUEST_TIMEOUT_US);
}

int usb_device_get_config(struct usb_device *dev, uint8_t index, void *buf,
			  uint16_t size)
{
	return usb_device_request(dev, USB_DIR_IN, USB_REQ_GET_DESCRIPTOR,
				  USB_DT_CONFIG << 8 | index, 0, buf, size);
}

int usb_device_set_config(struct usb_device *dev, uint8_t value)
{
	return usb_device_request(dev, 0, USB_REQ_SET_CONFIGURATION, value, 0,
				  nullptr, 0);
}

int usb_device_get_string(struct usb_device *dev, uint8_t index, char *text,
			  size_t size)
{
	size_t length, n = 0;
	int ret;

	if (size == 0)
		return USB_ERROR_ARGUMENT;
	text[0] = '\0';
	if (index == 0)
		return 0;

	/* 255 bytes is the most the length byte can say */
	ret = usb_device_request(dev, USB_DIR_IN, USB_REQ_GET_DESCRIPTOR,
				 USB_DT_STRING << 8 | index, USB_LANGID_EN_US,
				 dev->buf, UINT8_MAX);
	if (ret < 0)
		return ret;
	if (ret < USB_STRING_HEADER_SIZE)
		return USB_ERROR_TRANSFER;

	length = dev->buf[0] < ret ? dev->buf[0] : ret;
	for (size_t i = USB_STRING_HEADER_SIZE; i + 1 < length && n + 1 < size;
	     i += 2) {
		const uint16_t c = le_u16_load(&dev->buf[i]);

		text[n++] = c >= ' ' && c <= '~' ? c : '?';
	}
	text[n] = '\0';

	return n;
}

int usb_device_open(struct usb_device *dev, struct usb_pipe *pipe,
		    const struct usb_endpoint_descriptor *endpoint)
{
	return usb_pipe_open(dev->bus, pipe, dev->address,
			     endpoint->endpoint_address, endpoint->attributes,
			     endpoint->max_packet_size, endpoint->interval);
}

int usb_device_clear_halt(struct usb_device *dev, struct usb_pipe *pipe,
			  uint8_t endpoint)
{
	const int ret = usb_device_request(
		dev, USB_RECIP_ENDPOINT, USB_REQ_CLEAR_FEATURE,
		USB_FEATURE_ENDPOINT_HALT, endpoint, nullptr, 0);

	if (ret < 0)
		return ret;
	return usb_pipe_clear_halt(pipe);
}

/*
 * The descriptor at offset, when all of it is there. The first two bytes of
 * every descriptor are its length and its type.
 */
static const uint8_t *usb_config_at(const uint8_t *config, size_t size,
				    size_t offset)
{
	if (offset + 2 > size || config[offset] < 2 ||
	    config[offset] > size - offset) {
		return nullptr;
	}

	return &config[offset];
}

const struct usb_interface_descriptor *usb_config_find_interface(
	const void *config, size_t size, uint8_t class, uint8_t subclass,
	uint8_t protocol)
{
	const uint8_t *desc;

	for (size_t offset = 0; (desc = usb_config_at(config, size, offset));
	     offset += desc[0]) {
		const struct usb_interface_descriptor *interface =
			(const void *)desc;

		if (desc[1] == USB_DT_INTERFACE &&
		    desc[0] >= USB_DT_INTERFACE_SIZE &&
		    interface->alternate_setting == 0 &&
		    interface->interface_class == class &&
		    interface->interface_subclass == subclass &&
		    interface->interface_protocol == protocol) {
			return interface;
		}
	}

	return nullptr;
}

const struct usb_endpoint_descriptor *usb_config_find_endpoint(
	const void *config, size_t size,
	const struct usb_interface_descriptor *interface, uint8_t type, bool in)
{
	size_t offset = (const uint8_t *)interface - (const uint8_t *)config;
	const uint8_t *desc;

	/* The endpoints of an interface end where the next one starts */
	for (offset += interface->length;
	     (desc = usb_config_at(config, size, offset)) &&
	     desc[1] != USB_DT_INTERFACE;
	     offset += desc[0]) {
		const struct usb_endpoint_descriptor *endpoint =
			(const void *)desc;

		if (desc[1] == USB_DT_ENDPOINT &&
		    desc[0] >= USB_DT_ENDPOINT_SIZE &&
		    (endpoint->attributes & USB_ENDPOINT_XFER_MASK) == type &&
		    !(endpoint->endpoint_address & USB_DIR_IN) == !in) {
			return endpoint;
		}
	}

	return nullptr;
}
