/* SPDX-License-Identifier: MIT */
#ifndef USB_BUS_H
#define USB_BUS_H

#include <stdint.h>
#include "ehci.h"
#include "ohci.h"
#include "usb.h"

/*
 * A USB bus as a host: the EHCI and OHCI controllers of the bus as one, so
 * that a device of any speed works the same. Each bus has one root port, and
 * hubs are not handled. The memory rules of ehci.h hold here too.
 */
enum usb_speed {
	USB_SPEED_LOW,	/* 1.5 Mbit/s */
	USB_SPEED_FULL, /* 12 Mbit/s */
	USB_SPEED_HIGH, /* 480 Mbit/s */
};

enum usb_bus_state {
	USB_BUS_OFF,	    /* The port has no power */
	USB_BUS_EMPTY,	    /* No device */
	USB_BUS_CONNECTING, /* A device came, its port is being reset */
	USB_BUS_READY,	    /* It answers at address 0, see usb_device.h */
	USB_BUS_ERROR,	    /* The port reset failed, until the device goes */
};

struct usb_bus {
	struct ehci ehci;
	struct ohci ohci;
	enum usb_bus_state state;
	enum usb_speed speed; /* Of the device, once it is ready */
};

/* An open endpoint of a device, on the controller that has it */
struct usb_pipe {
	bool high_speed;
	union {
		struct ehci_pipe ehci;
		struct ohci_pipe ohci;
	};
};

/* Bring both controllers up, with the port off, see ehci_init() */
[[nodiscard]] int usb_bus_init(struct usb_bus *bus, enum ehci_bus number);
/* Power the port and both controllers down. The open pipes are gone. */
void usb_bus_fini(struct usb_bus *bus);
void usb_bus_set_power(struct usb_bus *bus, bool on);
/* Follow the port without waiting into bus->state, call it often */
void usb_bus_poll(struct usb_bus *bus);

/*
 * Open an endpoint of the device at address, with what its descriptor gives.
 * Control and bulk endpoints at every speed, interrupt ones only at full and
 * low speed. The packets start at DATA0.
 */
[[nodiscard]] int usb_pipe_open(struct usb_bus *bus, struct usb_pipe *pipe,
				uint8_t address, uint8_t endpoint,
				uint8_t attributes, uint16_t max_packet,
				uint8_t interval);
int usb_pipe_close(struct usb_pipe *pipe);

/*
 * Start a bulk or interrupt transfer and return at once, for at most
 * USB_MAX_TRANSFER bytes. usb_pipe_done() gives USB_ERROR_BUSY while it runs,
 * then the bytes moved or an error.
 */
#define USB_MAX_TRANSFER OHCI_MAX_TRANSFER
[[nodiscard]] int usb_pipe_start(struct usb_pipe *pipe, void *buf,
				 uint32_t size);
[[nodiscard]] int usb_pipe_done(struct usb_pipe *pipe);
int usb_pipe_abort(struct usb_pipe *pipe);
/* Only the host side of it, see usb_device_clear_halt() */
[[nodiscard]] int usb_pipe_clear_halt(struct usb_pipe *pipe);

/*
 * Move data of any size and wait for it, at most timeout_us. A short packet
 * ends it. Returns the bytes moved or an error.
 */
[[nodiscard]] int usb_pipe_transfer(struct usb_pipe *pipe, void *buf,
				    uint32_t size, uint32_t timeout_us);
/* A control transfer of setup->length bytes, the same way */
[[nodiscard]] int usb_pipe_control(struct usb_pipe *pipe,
				   const struct usb_setup *setup, void *buf,
				   uint32_t timeout_us);

#endif
