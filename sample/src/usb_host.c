/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <stdio.h>
#include <baremetal/libc.h>
#include <baremetal/syscon.h>
#include "sample_log.h"
#include "usb_host.h"

/* Every root port has one device, so any address does */
#define USB_HOST_ADDRESS     1
#define USB_HOST_STRING_SIZE 32

static const char *const usb_host_states[] = {
	[USB_BUS_OFF] = "port off",
	[USB_BUS_EMPTY] = "no device",
	[USB_BUS_CONNECTING] = "connecting",
	[USB_BUS_READY] = "device ready",
	[USB_BUS_ERROR] = "port reset failed",
};

static const char *const usb_host_speeds[] = {
	[USB_SPEED_LOW] = "low speed",
	[USB_SPEED_FULL] = "full speed",
	[USB_SPEED_HIGH] = "high speed",
};

static void usb_host_port_init(struct usb_host_port *port, const char *label,
			       enum screen_line line, enum ehci_bus number)
{
	struct ehci_info info;

	port->label = label;
	port->line = line;
	port->number = number;
	port->ret = usb_bus_init(&port->bus, number);
	if (port->ret < 0) {
		LOG("%s: bus %d init failed: %d\n", label, number, port->ret);
		return;
	}
	port->on = true;

	ehci_get_info(&port->bus.ehci, &info);
	LOG("%s: bus %d EHCI %x.%02x, %u port, %u companion, OHCI revision "
	    "0x%02" PRIX32 ", HCSPARAMS 0x%08" PRIX32 " HCCPARAMS 0x%08" PRIX32
	    "\n",
	    label, number, info.version >> 8, info.version & 0xFF, info.ports,
	    info.companions, info.ohci_revision, info.hcsparams,
	    info.hccparams);

	usb_bus_set_power(&port->bus, true);
}

void usb_host_init(struct usb_host *host)
{
	const int ret = syscon_dolce_usb_set_power(true);

	if (ret < 0)
		LOG("USB power on failed: %d\n", ret);
	usb_host_port_init(&host->ethernet, "Ethernet", LINE_USB_ETHERNET,
			   EHCI_BUS_2);
	usb_host_port_init(&host->port, "USB port", LINE_USB_PORT, EHCI_BUS_0);
}

void usb_host_draw_label(const struct screen *screen,
			 const struct usb_host *host)
{
	screen_label(screen, host->ethernet.line, host->ethernet.label);
	screen_label(screen, host->port.line, host->port.label);
}

/* Ask a new device who it is */
static void usb_host_identify(struct usb_host_port *port)
{
	struct usb_device *dev = &port->device;
	const struct usb_device_descriptor *desc = &dev->descriptor;
	char maker[USB_HOST_STRING_SIZE], product[USB_HOST_STRING_SIZE];
	const int ret = usb_device_init(dev, &port->bus, USB_HOST_ADDRESS);

	if (ret < 0) {
		snprintf(port->name, sizeof(port->name),
			 "device does not answer: %d", ret);
		LOG("%s: %s\n", port->label, port->name);
		return;
	}
	port->has_device = true;

	/* Both are empty when the device has none */
	usb_device_get_string(dev, desc->manufacturer_string, maker,
			      sizeof(maker));
	usb_device_get_string(dev, desc->product_string, product,
			      sizeof(product));
	snprintf(port->name, sizeof(port->name), "%04X:%04X %s %s",
		 desc->vendor_id, desc->product_id, maker, product);
	LOG("%s: %s, %s, USB %x.%02x, class 0x%02X\n", port->label, port->name,
	    usb_host_speeds[port->bus.speed], desc->bcd_usb >> 8,
	    desc->bcd_usb & 0xFF, desc->device_class);
}

static void usb_host_forget(struct usb_host_port *port)
{
	if (port->has_device)
		usb_device_fini(&port->device);
	port->has_device = false;
	port->name[0] = '\0';
}

static void usb_host_port_poll(struct screen *screen,
			       struct usb_host_port *port)
{
	enum usb_bus_state old, state;

	if (!port->on) {
		screen_text(screen, port->line, "init failed: %d", port->ret);
		return;
	}

	old = port->bus.state;
	state = usb_bus_poll(&port->bus);
	if (state != old) {
		LOG("%s: %s, PORTSC 0x%08" PRIX32 "\n", port->label,
		    usb_host_states[state],
		    ehci_port_status(&port->bus.ehci, 0));
		usb_host_forget(port);
		if (state == USB_BUS_READY)
			usb_host_identify(port);
	}
	screen_text(screen, port->line, "%s",
		    port->name[0] ? port->name : usb_host_states[state]);
}

void usb_host_poll(struct screen *screen, struct usb_host *host)
{
	usb_host_port_poll(screen, &host->ethernet);
	usb_host_port_poll(screen, &host->port);
}

static void usb_host_port_fini(struct usb_host_port *port)
{
	if (!port->on)
		return;

	usb_host_forget(port);
	usb_bus_fini(&port->bus);
	port->on = false;
}

void usb_host_fini(struct usb_host *host)
{
	usb_host_port_fini(&host->port);
	usb_host_port_fini(&host->ethernet);
	syscon_dolce_usb_set_power(false);
}
