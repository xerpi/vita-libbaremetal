/* SPDX-License-Identifier: MIT */
#ifndef OHCI_H
#define OHCI_H

#include <stdint.h>
#include "ehci.h"
#include "usb.h"
#include "utils.h"

/*
 * OHCI 1.0a host controllers, the companions of the EHCI ones. They do the
 * full and low speed devices that ehci_port_poll() hands over.
 *
 * This driver has control, bulk and interrupt endpoints, no isochronous ones,
 * and runs without interrupts like ehci.h. The same rules hold for the memory:
 * struct ohci, struct ohci_pipe and the buffers have to be where the
 * controller reaches them, and the driver does no cache maintenance.
 */

/* Every bus has a single root port */
#define OHCI_MAX_PORTS 1

/* HcRhPortStatus as it reads, OHCI 1.0a section 7.4.4 */
#define OHCI_PORT_STATUS_CONNECT	BIT(0)
#define OHCI_PORT_STATUS_ENABLE		BIT(1)
#define OHCI_PORT_STATUS_SUSPEND	BIT(2)
#define OHCI_PORT_STATUS_OVER_CURRENT	BIT(3)
#define OHCI_PORT_STATUS_RESET		BIT(4)
#define OHCI_PORT_STATUS_POWER		BIT(8)
#define OHCI_PORT_STATUS_LOW_SPEED	BIT(9)
#define OHCI_PORT_STATUS_CONNECT_CHANGE BIT(16)
#define OHCI_PORT_STATUS_ENABLE_CHANGE	BIT(17)
#define OHCI_PORT_STATUS_RESET_CHANGE	BIT(20)

/* What ohci_port_poll() is doing with a root port */
enum ohci_port_state {
	OHCI_PORT_OFF,	     /* Not powered */
	OHCI_PORT_EMPTY,     /* Powered, nothing connected */
	OHCI_PORT_DEBOUNCE,  /* A device came, waiting for it to settle */
	OHCI_PORT_RESETTING, /* Driving the reset on the port */
	OHCI_PORT_RECOVERY,  /* The reset ended, the device gets ready */
	OHCI_PORT_ENABLED,   /* Ready for transfers */
	OHCI_PORT_ERROR,     /* The reset did not end, until the device goes */
};

/* An endpoint descriptor, OHCI 1.0a section 4.2 */
struct ohci_ed {
	uint32_t flags;
	uint32_t tail; /* The list of transfers is empty when both are equal */
	uint32_t head; /* With the halt and the toggle in the low bits */
	uint32_t next;
};

/* A general transfer descriptor, OHCI 1.0a section 4.3.1 */
struct ohci_td {
	uint32_t flags;
	uint32_t buffer; /* The next byte, 0 once all of them moved */
	uint32_t next;
	uint32_t buffer_end; /* The last byte, not the one after it */
};

/* The memory the controller shares with the driver, section 4.4 */
#define OHCI_INTERRUPT_SLOTS 32
struct ohci_hcca {
	/* The interrupt endpoints of each frame, over and over */
	uint32_t interrupt[OHCI_INTERRUPT_SLOTS];
	uint16_t frame;
	uint16_t pad;
	uint32_t done_head;
	uint8_t reserved[120];
};
static_assert(sizeof(struct ohci_hcca) == 256);

/* Setup, data and status, then an empty one that ends the list */
#define OHCI_PIPE_TDS	  4
/* Most bytes in one transfer, what 2 pages hold from any address */
#define OHCI_MAX_TRANSFER 4096

/* An open endpoint of a device */
struct ohci_pipe {
	alignas(16) struct ohci_ed ed;
	alignas(16) struct ohci_td td[OHCI_PIPE_TDS];
	struct usb_setup setup;
	struct ohci *ohci;
	struct ohci_pipe *next; /* The next one of the same list */
	uint8_t type;		/* USB_ENDPOINT_XFER_CONTROL, _BULK or _INT */
	bool in;
	uint8_t period; /* Frames between the polls of an interrupt one */
	/* The transfer that runs or ran last */
	bool busy;
	uint8_t tds;
	int data_td; /* Negative without a data stage */
	uint32_t size;
	int result;
};

struct ohci_port {
	enum ohci_port_state state;
	uint32_t since_us; /* timer_get_us() when the state began */
	bool low_speed;	   /* Of the device on it, once enabled */
	uint32_t connects; /* Devices that stayed through the debounce */
};

struct ohci {
	alignas(256) struct ohci_hcca hcca;
	volatile void *regs;
	uint8_t ports;
	struct ohci_port port[OHCI_MAX_PORTS];
	struct ohci_pipe *control;
	struct ohci_pipe *bulk;
	struct ohci_pipe *interrupt; /* The longest period first */
};

/*
 * Reset the companion of an EHCI controller and run it with no pipes. After
 * ehci_init(), which clocks both. The root port gets its power, it stays
 * empty until the EHCI hands a device over.
 */
[[nodiscard]] int ohci_init(struct ohci *ohci, const struct ehci *ehci);
/* Stop the controller, before ehci_fini(). The open pipes are gone. */
void ohci_fini(struct ohci *ohci);

/* The HcRhPortStatus register of a root port */
uint32_t ohci_port_status(const struct ohci *ohci, int port);
/*
 * Follow a root port without waiting: debounce a new device and reset it. The
 * result is in port[port].state.
 */
void ohci_port_poll(struct ohci *ohci, int port);

/*
 * Open an endpoint of the device at address, with the endpoint address,
 * attributes, packet size and interval its descriptor gives. An interrupt
 * endpoint is polled at least that often. The packets start at DATA0.
 */
[[nodiscard]] int ohci_pipe_open(struct ohci *ohci, struct ohci_pipe *pipe,
				 uint8_t address, bool low_speed,
				 uint8_t endpoint, uint8_t attributes,
				 uint16_t max_packet, uint8_t interval);
/* Take the endpoint off the schedule, with the transfer it runs */
int ohci_pipe_close(struct ohci_pipe *pipe);

/*
 * Start a transfer and return at once. A control transfer moves setup->length
 * bytes in the direction of the request. A bulk or interrupt transfer ends
 * with a short packet or after size bytes, at most OHCI_MAX_TRANSFER for all.
 */
[[nodiscard]] int ohci_control_start(struct ohci_pipe *pipe,
				     const struct usb_setup *setup, void *buf);
[[nodiscard]] int ohci_data_start(struct ohci_pipe *pipe, void *buf,
				  uint32_t size);
/* USB_ERROR_BUSY while it runs, then the bytes moved or an error */
[[nodiscard]] int ohci_pipe_done(struct ohci_pipe *pipe);
/* Stop the transfer, the endpoint stays open */
int ohci_pipe_abort(struct ohci_pipe *pipe);
/*
 * Take transfers again after a bulk or interrupt one failed, from DATA0. The
 * device needs a CLEAR_FEATURE of its endpoint halt first. A control endpoint
 * does this by itself.
 */
[[nodiscard]] int ohci_pipe_clear_halt(struct ohci_pipe *pipe);

/*
 * The same, waiting until it is done and aborting it after timeout_us. Data
 * takes any size here, in pieces, and a short packet ends it. Both give the
 * bytes moved or an error.
 */
[[nodiscard]] int ohci_control(struct ohci_pipe *pipe,
			       const struct usb_setup *setup, void *buf,
			       uint32_t timeout_us);
[[nodiscard]] int ohci_data(struct ohci_pipe *pipe, void *buf, uint32_t size,
			    uint32_t timeout_us);

#endif
