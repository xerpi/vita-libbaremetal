/* SPDX-License-Identifier: MIT */
#ifndef USB_DEVICE_H
#define USB_DEVICE_H

#include <stddef.h>
#include <stdint.h>
#include "ehci.h"
#include "usb.h"

/*
 * A USB device seen from the host: its control endpoint and the standard
 * requests of USB 2.0 chapter 9. Only a high speed device on a root port,
 * hubs are not handled. The errors are the EHCI_ERROR_ ones.
 */
struct usb_device {
	struct ehci *ehci;
	struct ehci_pipe control;
	uint8_t address;
	struct usb_device_descriptor descriptor;
	/* Where the descriptors arrive that get converted here */
	alignas(4) uint8_t buf[256];
};

/*
 * Give the device on a port that just got enabled an address, 1 to 127, and
 * read its device descriptor. The device answers at address 0 before.
 */
int usb_device_init(struct usb_device *dev, struct ehci *ehci, uint8_t address);
/* Close the control endpoint, after the pipes the caller opened */
void usb_device_fini(struct usb_device *dev);

/*
 * A control request, buf goes to or comes from the device, by the direction
 * in request_type. Returns the bytes moved.
 */
int usb_device_request(struct usb_device *dev, uint8_t request_type,
		       uint8_t request, uint16_t value, uint16_t index,
		       void *buf, uint16_t size);
/*
 * Read a configuration with its interfaces and endpoints, as much of it as
 * fits. index counts from 0. Returns the bytes read.
 */
int usb_device_get_config(struct usb_device *dev, uint8_t index, void *buf,
			  uint16_t size);
/* Use a configuration, by its configuration_value. All pipes are at DATA0. */
int usb_device_set_config(struct usb_device *dev, uint8_t value);
/*
 * Read a string descriptor as ASCII, with a '?' for the other characters.
 * index 0 means the device has no such string and gives an empty one. Returns
 * the length of what is in text, which always ends with a zero.
 */
int usb_device_get_string(struct usb_device *dev, uint8_t index, char *text,
			  size_t size);
/*
 * After a bulk transfer that ended with EHCI_ERROR_STALL: end the halt of the
 * endpoint in the device and of its pipe
 */
int usb_device_clear_halt(struct usb_device *dev, struct ehci_pipe *pipe,
			  uint8_t endpoint);

#endif
