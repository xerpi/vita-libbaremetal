/* SPDX-License-Identifier: MIT */
#ifndef USB_HID_H
#define USB_HID_H

#include <stdint.h>
#include "usb_bus.h"
#include "usb_device.h"

/*
 * Keyboards and mice in the boot protocol of HID 1.11, appendix B, where every
 * device sends the same report. Only full and low speed ones, their interrupt
 * endpoint is on the OHCI, and only the first such interface of a device. The
 * functions return a USB_ERROR_ or this.
 */
#define USB_HID_ERROR_NONE -32 /* Neither a keyboard nor a mouse */

enum usb_hid_type {
	USB_HID_KEYBOARD = 1, /* The interface protocol numbers */
	USB_HID_MOUSE = 2,
};

/* The modifiers of a keyboard, the left ones, then the right ones 4 up */
#define USB_HID_MOD_CTRL       BIT(0)
#define USB_HID_MOD_SHIFT      BIT(1)
#define USB_HID_MOD_ALT	       BIT(2)
#define USB_HID_MOD_GUI	       BIT(3)
#define USB_HID_MOD_RIGHT(mod) ((mod) << 4)

#define USB_HID_MAX_KEYS 6

struct usb_hid_keyboard {
	uint8_t modifiers;
	/* The keys held down as HID usages, 0x04 is A, and 0 for none */
	uint8_t keys[USB_HID_MAX_KEYS];
};

struct usb_hid_mouse {
	uint8_t buttons; /* Left, right and middle from bit 0 */
	int8_t dx;	 /* Since the last report, to the right */
	int8_t dy;	 /* And down */
	int8_t wheel;	 /* 0 on a mouse that does not send it */
};

struct usb_hid {
	struct usb_device *dev;
	struct usb_pipe pipe;
	enum usb_hid_type type;
	uint8_t report_size; /* The packet size of the endpoint */
	/* The last report, only the one for the type is used */
	struct usb_hid_keyboard keyboard;
	struct usb_hid_mouse mouse;
	alignas(4) uint8_t buf[64];
};

/*
 * Configure the device that usb_device_init() found and start listening.
 * USB_HID_ERROR_NONE leaves it as it was.
 */
[[nodiscard]] int usb_hid_init(struct usb_hid *hid, struct usb_device *dev);
/* Before usb_device_fini() */
void usb_hid_fini(struct usb_hid *hid);
/*
 * 1 when a new report came, 0 when there is nothing new, without waiting. An
 * error stays until usb_hid_init() starts over.
 */
[[nodiscard]] int usb_hid_poll(struct usb_hid *hid);

#endif
