/* SPDX-License-Identifier: MIT */
#ifndef USB_DEVICE_H
#define USB_DEVICE_H

#include <stddef.h>
#include <stdint.h>
#include "usb.h"
#include "usb_bus.h"

/*
 * A USB device seen from the host: its control endpoint and the standard
 * requests of USB 2.0 chapter 9. The errors are the USB_ERROR_ ones.
 */
struct usb_device {
	struct usb_bus *bus;
	struct usb_pipe control;
	uint8_t address;
	struct usb_device_descriptor descriptor;
	/* Where the descriptors arrive that get converted here */
	alignas(4) uint8_t buf[256];
};

/*
 * Give the device on a bus that just got ready an address, 1 to 127, and
 * read its device descriptor. The device answers at address 0 before.
 */
[[nodiscard]] int usb_device_init(struct usb_device *dev, struct usb_bus *bus,
				  uint8_t address);
/* Close the control endpoint, after the pipes the caller opened */
void usb_device_fini(struct usb_device *dev);

/*
 * A control request, buf goes to or comes from the device, by the direction
 * in request_type. Returns the bytes moved.
 */
[[nodiscard]] int usb_device_request(struct usb_device *dev,
				     uint8_t request_type, uint8_t request,
				     uint16_t value, uint16_t index, void *buf,
				     uint16_t size);
/*
 * Read a configuration with its interfaces and endpoints, as much of it as
 * fits. index counts from 0. Returns the bytes read.
 */
[[nodiscard]] int usb_device_get_config(struct usb_device *dev, uint8_t index,
					void *buf, uint16_t size);
/* Use a configuration, by its configuration_value. All pipes are at DATA0. */
[[nodiscard]] int usb_device_set_config(struct usb_device *dev, uint8_t value);
/*
 * Read a string descriptor as ASCII, with a '?' for the other characters.
 * index 0 means the device has no such string and gives an empty one. Returns
 * the length of what is in text, which always ends with a zero.
 */
int usb_device_get_string(struct usb_device *dev, uint8_t index, char *text,
			  size_t size);
/* Open an endpoint of the device, after usb_device_set_config() */
[[nodiscard]] int usb_device_open(
	struct usb_device *dev, struct usb_pipe *pipe,
	const struct usb_endpoint_descriptor *endpoint);
/*
 * After a transfer that ended with USB_ERROR_STALL: end the halt of the
 * endpoint in the device and of its pipe
 */
[[nodiscard]] int usb_device_clear_halt(struct usb_device *dev,
					struct usb_pipe *pipe,
					uint8_t endpoint);

/*
 * Search the size bytes that usb_device_get_config() read. The first interface
 * of a class, in its default setting, and an endpoint of that interface by its
 * type, USB_ENDPOINT_XFER_*, and direction. Null when there is none.
 */
const struct usb_interface_descriptor *usb_config_find_interface(
	const void *config, size_t size, uint8_t class, uint8_t subclass,
	uint8_t protocol);
const struct usb_endpoint_descriptor *usb_config_find_endpoint(
	const void *config, size_t size,
	const struct usb_interface_descriptor *interface, uint8_t type,
	bool in);

#endif
