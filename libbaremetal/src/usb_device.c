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

static int usb_device_open_control(struct usb_device *dev, uint8_t address)
{
	dev->address = address;
	return ehci_pipe_open(dev->ehci, &dev->control, address, 0,
			      USB_ENDPOINT_XFER_CONTROL,
			      USB_MAX_PACKET_SIZE0_HS);
}

int usb_device_init(struct usb_device *dev, struct ehci *ehci, uint8_t address)
{
	int ret;

	if (address == 0)
		return EHCI_ERROR_ARGUMENT;

	memset(dev, 0, sizeof(*dev));
	dev->ehci = ehci;

	ret = usb_device_open_control(dev, 0);
	if (ret < 0)
		return ret;
	ret = usb_device_request(dev, 0, USB_REQ_SET_ADDRESS, address, 0,
				 nullptr, 0);
	usb_device_fini(dev);
	if (ret < 0)
		return ret;
	mdelay(USB_SET_ADDRESS_RECOVERY_MS);

	ret = usb_device_open_control(dev, address);
	if (ret < 0)
		return ret;
	ret = usb_device_request(dev, USB_DIR_IN, USB_REQ_GET_DESCRIPTOR,
				 USB_DT_DEVICE << 8, 0, dev->buf,
				 sizeof(dev->descriptor));
	if (ret >= 0 && (size_t)ret < sizeof(dev->descriptor))
		ret = EHCI_ERROR_TRANSFER;
	if (ret < 0) {
		usb_device_fini(dev);
		return ret;
	}
	memcpy(&dev->descriptor, dev->buf, sizeof(dev->descriptor));

	return 0;
}

void usb_device_fini(struct usb_device *dev)
{
	ehci_pipe_close(&dev->control);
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

	return ehci_control(&dev->control, &setup, buf, USB_REQUEST_TIMEOUT_US);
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
		return EHCI_ERROR_ARGUMENT;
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
		return EHCI_ERROR_TRANSFER;

	length = dev->buf[0] < ret ? dev->buf[0] : ret;
	for (size_t i = USB_STRING_HEADER_SIZE; i + 1 < length && n + 1 < size;
	     i += 2) {
		const uint16_t c = le_u16_load(&dev->buf[i]);

		text[n++] = c >= ' ' && c <= '~' ? c : '?';
	}
	text[n] = '\0';

	return n;
}

int usb_device_clear_halt(struct usb_device *dev, struct ehci_pipe *pipe,
			  uint8_t endpoint)
{
	const int ret = usb_device_request(
		dev, USB_RECIP_ENDPOINT, USB_REQ_CLEAR_FEATURE,
		USB_FEATURE_ENDPOINT_HALT, endpoint, nullptr, 0);

	if (ret < 0)
		return ret;
	return ehci_pipe_clear_halt(pipe);
}
