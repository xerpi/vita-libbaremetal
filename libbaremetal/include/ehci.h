/* SPDX-License-Identifier: MIT */
#ifndef EHCI_H
#define EHCI_H

#include <stdbool.h>
#include <stdint.h>
#include "usb_phy.h"
#include "utils.h"

/*
 * USB 2.0 host controllers, EHCI 1.0 with an OHCI companion for the full
 * and low speed devices. Every bus has one, see usb_phy.h for how it shares
 * the PHY with the device controller. Each bus has one root port.
 *
 * This driver only powers a controller up and down and drives the root
 * port. It runs no schedules yet, so it moves no data, and it does not
 * drive the OHCI, so a full or low speed device is handed over and left
 * there. With no interrupts, ehci_port_poll() has to be called often to
 * follow the devices coming and going.
 *
 * The caller turns VBUS on first, see syscon_acc_usb_set_power(). On the
 * PSTV a high speed device sits on bus 2, powered by
 * syscon_dolce_usb_set_power().
 */
enum ehci_bus {
	EHCI_BUS_0,
	EHCI_BUS_1,
	EHCI_BUS_2,
	EHCI_BUS_COUNT,
};

#define EHCI_ERROR_ARGUMENT -1
#define EHCI_ERROR_PHY	    -2 /* The PHY did not come up */
#define EHCI_ERROR_TIMEOUT  -3 /* The controller did not halt or reset */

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
 * bring the PHY up, then reset the controller and run it with no schedules.
 * The root port stays unpowered. Do not run udc on the same bus meanwhile.
 */
int ehci_init(struct ehci *ehci, enum ehci_bus bus);
/*
 * Power the ports off, halt and reset the controller, and park the bus,
 * which gives the PHY back to the device controller
 */
void ehci_fini(struct ehci *ehci);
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

#endif
