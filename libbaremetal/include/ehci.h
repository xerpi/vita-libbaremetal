/* SPDX-License-Identifier: MIT */
#ifndef EHCI_H
#define EHCI_H

#include <stdbool.h>
#include <stdint.h>
#include "usb.h"
#include "usb_phy.h"
#include "utils.h"

/*
 * USB 2.0 host controllers, EHCI 1.0 with an OHCI companion for the full
 * and low speed devices. Every bus has one, see usb_phy.h for how it shares
 * the PHY with the device controller. Each bus has one root port.
 *
 * This driver powers a controller up and down, drives the root port and moves
 * data on control and bulk endpoints. It has no periodic schedule, so no
 * interrupt and isochronous endpoints, and it does not drive the OHCI, so a
 * full or low speed device is handed over and left there. With no interrupts,
 * ehci_port_poll() has to be called often to follow the devices coming and
 * going.
 *
 * The controller reads struct ehci and struct ehci_pipe from memory and moves
 * the data by itself, so both and the buffers have to be in memory it reaches
 * and stay where they are. The driver does no cache maintenance.
 *
 * The caller turns VBUS on first, see syscon_acc_usb_set_power(). On the PSTV
 * syscon_dolce_usb_set_power() powers the Ethernet adapter on bus 2.
 */
enum ehci_bus {
	EHCI_BUS_0,
	EHCI_BUS_1,
	EHCI_BUS_2,
	EHCI_BUS_COUNT,
};

#define EHCI_ERROR_ARGUMENT -1
#define EHCI_ERROR_PHY	    -2 /* The PHY did not come up */
#define EHCI_ERROR_TIMEOUT  -3 /* The controller or the device took too long */
#define EHCI_ERROR_BUSY	    -4 /* The transfer is still running */
#define EHCI_ERROR_STALL    -5 /* The device refused the transfer */
#define EHCI_ERROR_TRANSFER -6 /* No valid answer in 3 tries, or it is gone */
#define EHCI_ERROR_BABBLE   -7 /* The device sent more than it should */
#define EHCI_ERROR_MEMORY   -8 /* The controller was too slow with memory */

/* Every bus has a single root port */
#define EHCI_MAX_PORTS 1

/* PORTSC, EHCI 1.0 section 2.3.9 */
#define EHCI_PORTSC_CONNECT		BIT(0)
#define EHCI_PORTSC_CONNECT_CHANGE	BIT(1)
#define EHCI_PORTSC_ENABLE		BIT(2)
#define EHCI_PORTSC_ENABLE_CHANGE	BIT(3)
#define EHCI_PORTSC_OVER_CURRENT	BIT(4)
#define EHCI_PORTSC_OVER_CURRENT_CHANGE BIT(5)
#define EHCI_PORTSC_RESUME		BIT(6)
#define EHCI_PORTSC_SUSPEND		BIT(7)
#define EHCI_PORTSC_RESET		BIT(8)
#define EHCI_PORTSC_LINE_SHIFT		10
#define EHCI_PORTSC_LINE_MASK		(3 << EHCI_PORTSC_LINE_SHIFT)
#define EHCI_PORTSC_POWER		BIT(12)
#define EHCI_PORTSC_OWNER BIT(13) /* The companion owns the port */

/* The line state in PORTSC, while the port is not enabled */
enum ehci_line_state {
	EHCI_LINE_SE0 = 0,
	EHCI_LINE_K = 1, /* A low speed device */
	EHCI_LINE_J = 2,
	EHCI_LINE_UNDEFINED = 3,
};

/* What ehci_port_poll() is doing with a root port */
enum ehci_port_state {
	EHCI_PORT_OFF,	     /* Not powered */
	EHCI_PORT_EMPTY,     /* Powered, nothing connected */
	EHCI_PORT_DEBOUNCE,  /* A device came, waiting for it to settle */
	EHCI_PORT_RESETTING, /* Driving the reset on the port */
	EHCI_PORT_RECOVERY,  /* The reset ended, the device gets ready */
	EHCI_PORT_ENABLED,   /* A high speed device, ready for transfers */
	EHCI_PORT_COMPANION, /* A full or low speed device, on the OHCI */
	EHCI_PORT_ERROR,     /* The reset did not end, until the device goes */
};

/* A queue head, one per endpoint, EHCI 1.0 section 3.6 */
struct ehci_qh {
	uint32_t next;
	uint32_t characteristics;
	uint32_t capabilities;
	/* The controller keeps the transfer it works on here */
	uint32_t current_qtd;
	uint32_t next_qtd;
	uint32_t alt_next_qtd;
	uint32_t token;
	uint32_t buffer[5];
};

/* A transfer descriptor, EHCI 1.0 section 3.5 */
struct ehci_qtd {
	uint32_t next;
	uint32_t alt_next; /* Where to go on after a short packet */
	uint32_t token;
	uint32_t buffer[5]; /* The start, then the 4 KiB pages after it */
};

/* The setup, data and status stages of a control transfer */
#define EHCI_PIPE_QTDS	  3
/* Most bytes in one transfer, what 5 pages hold from any address */
#define EHCI_MAX_TRANSFER 16384

/* An open endpoint of a device */
struct ehci_pipe {
	alignas(64) struct ehci_qh qh;
	alignas(64) struct ehci_qtd qtd[EHCI_PIPE_QTDS];
	struct usb_setup setup;
	struct ehci *ehci;
	struct ehci_pipe *next; /* In the order of the schedule */
	uint8_t type;		/* USB_ENDPOINT_XFER_CONTROL or _BULK */
	bool in;
	uint16_t max_packet;
	/* The transfer that runs or ran last */
	bool busy;
	uint8_t qtds;
	int data_qtd; /* Negative without a data stage */
	uint32_t size;
	int result;
};

struct ehci_port {
	enum ehci_port_state state;
	uint32_t since_us; /* timer_get_us() when the state began */
	uint32_t connects; /* Devices that stayed through the debounce */
};

struct ehci {
	enum ehci_bus bus;
	struct usb_phy phy;
	volatile void *caps;
	volatile void *regs; /* The operational registers */
	uint8_t ports;
	struct ehci_port port[EHCI_MAX_PORTS];
	/* The head of the asynchronous schedule, and the pipes after it */
	alignas(64) struct ehci_qh head;
	struct ehci_pipe *pipes;
};

/* What the capability registers tell, EHCI 1.0 section 2.2 */
struct ehci_info {
	uint16_t version; /* HCIVERSION, in BCD: 0x0100 is 1.00 */
	uint8_t ports;
	uint8_t companions;
	uint8_t ports_per_companion;
	bool port_power_control;
	bool addressing_64bit;
	bool programmable_frame_list;
	bool async_park;
	uint8_t isochronous_threshold;
	uint32_t hcsparams;
	uint32_t hccparams;
	uint32_t ohci_revision; /* HcRevision of the companion, 0x10 is 1.0 */
};

/*
 * Take the PHY of the bus for the host controller, clock the controller and
 * bring the PHY up, then reset the controller and run it with no pipes. The
 * root port stays unpowered. Do not run udc on the same bus meanwhile.
 */
int ehci_init(struct ehci *ehci, enum ehci_bus bus);
/*
 * Power the ports off, halt and reset the controller, and park the bus,
 * which gives the PHY back to the device controller. The open pipes are gone.
 */
void ehci_fini(struct ehci *ehci);
/*
 * Read what the controller supports. Only between ehci_init() and
 * ehci_fini(): it reads a register of the companion too, and an access to a
 * controller without its clock hangs the bus until a power cycle.
 */
void ehci_get_info(const struct ehci *ehci, struct ehci_info *info);

/* The PORTSC register of a root port */
uint32_t ehci_port_status(const struct ehci *ehci, int port);
void ehci_port_set_power(struct ehci *ehci, int port, bool on);
/*
 * Follow a powered root port without waiting: debounce a new device, reset
 * the port, keep a high speed device and hand a full or low speed one to
 * the OHCI companion. A device that goes brings the port back to empty.
 */
enum ehci_port_state ehci_port_poll(struct ehci *ehci, int port);

/*
 * Open an endpoint of the high speed device at address, with the endpoint
 * address, attributes and packet size its descriptor gives. Only control and
 * bulk endpoints. The packets start at DATA0.
 */
int ehci_pipe_open(struct ehci *ehci, struct ehci_pipe *pipe, uint8_t address,
		   uint8_t endpoint, uint8_t attributes, uint16_t max_packet);
/* Take the endpoint off the schedule, with the transfer it runs */
int ehci_pipe_close(struct ehci_pipe *pipe);

/*
 * Start a transfer and return at once. A control transfer moves setup->length
 * bytes in the direction of the request. A bulk transfer ends with a short
 * packet or after size bytes, at most EHCI_MAX_TRANSFER for both.
 */
int ehci_control_start(struct ehci_pipe *pipe, const struct usb_setup *setup,
		       void *buf);
int ehci_bulk_start(struct ehci_pipe *pipe, void *buf, uint32_t size);
/* EHCI_ERROR_BUSY while it runs, then the bytes moved or an error */
int ehci_pipe_done(struct ehci_pipe *pipe);
/* Stop the transfer, the endpoint stays open */
int ehci_pipe_abort(struct ehci_pipe *pipe);
/*
 * Take transfers again after a bulk one failed, and go back to DATA0. The
 * device needs a CLEAR_FEATURE of its endpoint halt first. A control endpoint
 * does this by itself.
 */
int ehci_pipe_clear_halt(struct ehci_pipe *pipe);

/*
 * The same, waiting until it is done and aborting it after timeout_us. Bulk
 * takes any size here, in pieces, and a short packet ends it. Both give the
 * bytes moved or an error.
 */
int ehci_control(struct ehci_pipe *pipe, const struct usb_setup *setup,
		 void *buf, uint32_t timeout_us);
int ehci_bulk(struct ehci_pipe *pipe, void *buf, uint32_t size,
	      uint32_t timeout_us);

#endif
