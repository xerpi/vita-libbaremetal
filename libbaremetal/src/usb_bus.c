/* SPDX-License-Identifier: MIT */
#include "usb_bus.h"
#include "libc.h"

int usb_bus_init(struct usb_bus *bus, enum ehci_bus number)
{
	int ret;

	memset(bus, 0, sizeof(*bus));

	ret = ehci_init(&bus->ehci, number);
	if (ret < 0)
		return ret;
	ret = ohci_init(&bus->ohci, &bus->ehci);
	if (ret < 0)
		ehci_fini(&bus->ehci);

	return ret;
}

void usb_bus_fini(struct usb_bus *bus)
{
	ohci_fini(&bus->ohci);
	ehci_fini(&bus->ehci);
	bus->state = USB_BUS_OFF;
}

void usb_bus_set_power(struct usb_bus *bus, bool on)
{
	ehci_port_set_power(&bus->ehci, 0, on);
	bus->state = on ? USB_BUS_EMPTY : USB_BUS_OFF;
}

/* The EHCI gave the port away, see how far its companion is with the device */
static enum usb_bus_state usb_bus_poll_companion(struct usb_bus *bus)
{
	switch (ohci_port_poll(&bus->ohci, 0)) {
	case OHCI_PORT_ENABLED:
		bus->speed = bus->ohci.port[0].low_speed ? USB_SPEED_LOW
							 : USB_SPEED_FULL;
		return USB_BUS_READY;
	case OHCI_PORT_ERROR:
		return USB_BUS_ERROR;
	case OHCI_PORT_OFF:
	case OHCI_PORT_EMPTY:
		/* Not there yet, or gone again if it was ready before */
		return bus->state == USB_BUS_READY ? USB_BUS_EMPTY
						   : bus->state;
	default:
		return USB_BUS_CONNECTING;
	}
}

enum usb_bus_state usb_bus_poll(struct usb_bus *bus)
{
	switch (ehci_port_poll(&bus->ehci, 0)) {
	case EHCI_PORT_OFF:
		bus->state = USB_BUS_OFF;
		break;
	case EHCI_PORT_EMPTY:
		/* Lets the companion see its device go */
		ohci_port_poll(&bus->ohci, 0);
		bus->state = USB_BUS_EMPTY;
		break;
	case EHCI_PORT_ENABLED:
		bus->speed = USB_SPEED_HIGH;
		bus->state = USB_BUS_READY;
		break;
	case EHCI_PORT_COMPANION:
		bus->state = usb_bus_poll_companion(bus);
		break;
	case EHCI_PORT_ERROR:
		bus->state = USB_BUS_ERROR;
		break;
	default:
		bus->state = USB_BUS_CONNECTING;
		break;
	}

	return bus->state;
}

int usb_pipe_open(struct usb_bus *bus, struct usb_pipe *pipe, uint8_t address,
		  uint8_t endpoint, uint8_t attributes, uint16_t max_packet,
		  uint8_t interval)
{
	pipe->high_speed = bus->speed == USB_SPEED_HIGH;
	if (pipe->high_speed) {
		return ehci_pipe_open(&bus->ehci, &pipe->ehci, address,
				      endpoint, attributes, max_packet);
	}

	return ohci_pipe_open(&bus->ohci, &pipe->ohci, address,
			      bus->speed == USB_SPEED_LOW, endpoint, attributes,
			      max_packet, interval);
}

int usb_pipe_close(struct usb_pipe *pipe)
{
	return pipe->high_speed ? ehci_pipe_close(&pipe->ehci)
				: ohci_pipe_close(&pipe->ohci);
}

int usb_pipe_start(struct usb_pipe *pipe, void *buf, uint32_t size)
{
	if (size > USB_MAX_TRANSFER)
		return USB_ERROR_ARGUMENT;

	return pipe->high_speed ? ehci_bulk_start(&pipe->ehci, buf, size)
				: ohci_data_start(&pipe->ohci, buf, size);
}

int usb_pipe_done(struct usb_pipe *pipe)
{
	return pipe->high_speed ? ehci_pipe_done(&pipe->ehci)
				: ohci_pipe_done(&pipe->ohci);
}

int usb_pipe_abort(struct usb_pipe *pipe)
{
	return pipe->high_speed ? ehci_pipe_abort(&pipe->ehci)
				: ohci_pipe_abort(&pipe->ohci);
}

int usb_pipe_clear_halt(struct usb_pipe *pipe)
{
	return pipe->high_speed ? ehci_pipe_clear_halt(&pipe->ehci)
				: ohci_pipe_clear_halt(&pipe->ohci);
}

int usb_pipe_transfer(struct usb_pipe *pipe, void *buf, uint32_t size,
		      uint32_t timeout_us)
{
	return pipe->high_speed
		       ? ehci_bulk(&pipe->ehci, buf, size, timeout_us)
		       : ohci_data(&pipe->ohci, buf, size, timeout_us);
}

int usb_pipe_control(struct usb_pipe *pipe, const struct usb_setup *setup,
		     void *buf, uint32_t timeout_us)
{
	return pipe->high_speed
		       ? ehci_control(&pipe->ehci, setup, buf, timeout_us)
		       : ohci_control(&pipe->ohci, setup, buf, timeout_us);
}
