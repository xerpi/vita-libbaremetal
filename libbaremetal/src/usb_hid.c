/* SPDX-License-Identifier: MIT */
#include "usb_hid.h"
#include "libc.h"
#include "utils.h"

#define USB_CLASS_HID	      0x03
#define USB_HID_SUBCLASS_BOOT 0x01

/* HID 1.11 section 7.2 */
#define USB_HID_REQ_SET_IDLE	 0x0A
#define USB_HID_REQ_SET_PROTOCOL 0x0B
#define USB_HID_PROTOCOL_BOOT	 0

/* The smallest reports, a mouse may leave its wheel out */
#define USB_HID_KEYBOARD_SIZE 8
#define USB_HID_MOUSE_SIZE    3
#define USB_HID_MOUSE_WHEEL   3
/* Every key has this usage when more are down than fit */
#define USB_HID_KEY_ROLLOVER  1

static int usb_hid_request(struct usb_hid *hid, uint8_t request, uint16_t value,
			   uint8_t interface)
{
	return usb_device_request(hid->dev,
				  USB_TYPE_CLASS | USB_RECIP_INTERFACE, request,
				  value, interface, nullptr, 0);
}

int usb_hid_init(struct usb_hid *hid, struct usb_device *dev)
{
	const uint8_t *config = dev->buf;
	const struct usb_config_descriptor *head = (const void *)config;
	const struct usb_interface_descriptor *interface;
	const struct usb_endpoint_descriptor *endpoint;
	int ret;

	memset(hid, 0, sizeof(*hid));
	hid->dev = dev;

	ret = usb_device_get_config(dev, 0, dev->buf, sizeof(dev->buf));
	if (ret < 0)
		return ret;
	if (ret < USB_DT_CONFIG_SIZE)
		return USB_HID_ERROR_NONE;
	hid->type = USB_HID_KEYBOARD;
	interface = usb_config_find_interface(config, ret, USB_CLASS_HID,
					      USB_HID_SUBCLASS_BOOT,
					      USB_HID_KEYBOARD);
	if (!interface) {
		hid->type = USB_HID_MOUSE;
		interface = usb_config_find_interface(
			config, ret, USB_CLASS_HID, USB_HID_SUBCLASS_BOOT,
			USB_HID_MOUSE);
	}
	if (!interface)
		return USB_HID_ERROR_NONE;
	endpoint = usb_config_find_endpoint(config, ret, interface,
					    USB_ENDPOINT_XFER_INT, true);
	if (!endpoint || endpoint->max_packet_size > sizeof(hid->buf))
		return USB_HID_ERROR_NONE;
	hid->report_size = endpoint->max_packet_size;

	ret = usb_device_set_config(dev, head->configuration_value);
	if (ret < 0)
		return ret;
	ret = usb_hid_request(hid, USB_HID_REQ_SET_PROTOCOL,
			      USB_HID_PROTOCOL_BOOT,
			      interface->interface_number);
	if (ret < 0)
		return ret;
	/* Only a report when something changes. Not every mouse takes it. */
	ret = usb_hid_request(hid, USB_HID_REQ_SET_IDLE, 0,
			      interface->interface_number);
	if (ret < 0 && ret != USB_ERROR_STALL)
		return ret;

	ret = usb_device_open(dev, &hid->pipe, endpoint);
	if (ret < 0)
		return ret;
	ret = usb_pipe_start(&hid->pipe, hid->buf, hid->report_size);
	if (ret < 0)
		usb_pipe_close(&hid->pipe);

	return ret;
}

void usb_hid_fini(struct usb_hid *hid)
{
	usb_pipe_close(&hid->pipe);
}

/* Take the report in the buffer over, false when it says nothing */
static bool usb_hid_parse(struct usb_hid *hid, uint32_t size)
{
	const uint8_t *buf = hid->buf;

	if (hid->type == USB_HID_MOUSE) {
		if (size < USB_HID_MOUSE_SIZE)
			return false;
		hid->mouse.buttons = buf[0];
		hid->mouse.dx = buf[1];
		hid->mouse.dy = buf[2];
		hid->mouse.wheel = size > USB_HID_MOUSE_WHEEL
					   ? buf[USB_HID_MOUSE_WHEEL]
					   : 0;
		return true;
	}

	/* The byte between the modifiers and the keys is reserved */
	if (size < USB_HID_KEYBOARD_SIZE || buf[2] == USB_HID_KEY_ROLLOVER)
		return false;
	hid->keyboard.modifiers = buf[0];
	memcpy(hid->keyboard.keys, &buf[2], USB_HID_MAX_KEYS);

	return true;
}

int usb_hid_poll(struct usb_hid *hid)
{
	const int size = usb_pipe_done(&hid->pipe);
	bool changed;
	int ret;

	if (size == USB_ERROR_BUSY)
		return 0;
	if (size < 0)
		return size;

	changed = usb_hid_parse(hid, size);
	ret = usb_pipe_start(&hid->pipe, hid->buf, hid->report_size);

	return ret < 0 ? ret : changed;
}
