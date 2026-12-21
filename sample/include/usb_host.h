/* SPDX-License-Identifier: MIT */
#ifndef USB_HOST_H
#define USB_HOST_H

#include <stdint.h>
#include <baremetal/ehci.h>
#include "screen.h"

/*
 * The USB host controller of bus 2 on the PSTV, with the device behind it.
 * The handhelds use bus 2 for the USB serial port instead.
 */
struct usb_host {
	struct ehci ehci;
	struct ehci_info info;
	int ret; /* From ehci_init() */
	bool on;
};

/* Power the bus and the device up, the port poll takes it from there */
void usb_host_init(struct usb_host *host);
void usb_host_draw_label(const struct screen *screen);
/* Follow the port, the line and the log show each change */
void usb_host_poll(struct screen *screen, struct usb_host *host);
/* Power the port, the controller and the device down */
void usb_host_fini(struct usb_host *host);

#endif
