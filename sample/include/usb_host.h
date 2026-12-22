/* SPDX-License-Identifier: MIT */
#ifndef USB_HOST_H
#define USB_HOST_H

#include <stdint.h>
#include <baremetal/usb_bus.h>
#include <baremetal/usb_device.h>
#include <baremetal/usb_hid.h>
#include <baremetal/usb_storage.h>
#include "screen.h"

/* What is known about the device on a port, as text */
#define USB_HOST_NAME_SIZE 48

/* Which driver took the device on a port */
enum usb_host_driver {
	USB_HOST_DRIVER_NONE,
	USB_HOST_DRIVER_STORAGE,
	USB_HOST_DRIVER_HID,
};

/* A bus with its host controller and the device on its port */
struct usb_host_port {
	const char *label;
	enum screen_line line;
	enum ehci_bus number;
	struct usb_bus bus;
	int ret; /* From usb_bus_init() */
	bool on;
	struct usb_device device;
	bool has_device; /* The device answered */
	enum usb_host_driver driver;
	struct usb_storage storage;
	struct usb_hid hid;
	/* Where the mouse got to, from where it was plugged in */
	int mouse_x;
	int mouse_y;
	char name[USB_HOST_NAME_SIZE];
};

/*
 * The USB host controllers of the PSTV, one with the Ethernet adapter and one
 * with the USB-A port. The handhelds use bus 2 for the USB serial port instead.
 */
struct usb_host {
	struct usb_host_port ethernet;
	struct usb_host_port port;
};

/* Power the buses and the ports up, the port poll takes it from there */
void usb_host_init(struct usb_host *host);
void usb_host_draw_label(const struct screen *screen,
			 const struct usb_host *host);
/* Follow the ports, the lines and the log show each change */
void usb_host_poll(struct screen *screen, struct usb_host *host);
/* Power the ports, the controllers and the devices down */
void usb_host_fini(struct usb_host *host);

#endif
