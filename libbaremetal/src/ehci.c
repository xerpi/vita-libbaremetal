/* SPDX-License-Identifier: MIT */
#include "ehci.h"
#include "libc.h"
#include "pervasive.h"
#include "timer.h"
#include "utils.h"

/*
 * One page per bus, the EHCI registers first and the OHCI ones after. The
 * board specific parts of a bus, its data line switch and its PHY settings,
 * are handled by usb_phy.c.
 */
static volatile void *const ehci_bases[EHCI_BUS_COUNT] = {
	[EHCI_BUS_0] = (volatile void *)0xE40E0000,
	[EHCI_BUS_1] = (volatile void *)0xE40B0000,
	[EHCI_BUS_2] = (volatile void *)0xE4020000,
};

#define EHCI_OHCI_OFFSET 0x200

/* Capability registers, EHCI 1.0 section 2.2 */
#define EHCI_CAP_REG_CAPLENGTH 0x00 /* HCIVERSION in bits 16 to 31 */
#define EHCI_CAP_REG_HCSPARAMS 0x04
#define EHCI_CAP_REG_HCCPARAMS 0x08

#define EHCI_CAPLENGTH_MASK   0xFF
#define EHCI_HCIVERSION_SHIFT 16
#define EHCI_HCS_N_PORTS(x)   ((x) & 0xF)
#define EHCI_HCS_PPC	      BIT(4)
#define EHCI_HCS_N_PCC(x)     (((x) >> 8) & 0xF)
#define EHCI_HCS_N_CC(x)      (((x) >> 12) & 0xF)
#define EHCI_HCC_64BIT	      BIT(0)
#define EHCI_HCC_PROGRAMMABLE BIT(1)
#define EHCI_HCC_ASYNC_PARK   BIT(2)
#define EHCI_HCC_IST(x)	      (((x) >> 4) & 0xF)

/* Operational registers, EHCI 1.0 section 2.3 */
#define EHCI_REG_USBCMD	    0x00
#define EHCI_REG_USBSTS	    0x04
#define EHCI_REG_USBINTR    0x08
#define EHCI_REG_CONFIGFLAG 0x40
#define EHCI_REG_PORTSC(n)  (0x44 + 4 * (n))

#define EHCI_USBCMD_RUN	  BIT(0)
#define EHCI_USBCMD_RESET BIT(1)
/* The interrupt threshold, 8 microframes is the default */
#define EHCI_USBCMD_ITC_8 (8 << 16)

#define EHCI_USBSTS_HALTED BIT(12)
#define EHCI_USBSTS_ALL	   0x3F /* Write 1 to clear */

#define EHCI_CONFIGFLAG_ROUTE BIT(0) /* The ports go to the EHCI */

/*
 * Packet buffer thresholds in words, a register the Synopsys cores have after
 * the port ones. An OUT packet goes out once the OUT threshold is buffered,
 * all of a high speed packet, and an IN packet goes to memory in bursts of the
 * IN threshold. The STi EHCI driver of Linux sets the same register.
 */
#define EHCI_REG_INSNREG01		0x84
#define EHCI_INSNREG01_OUT_THRESHOLD(x) ((x) << 16)
#define EHCI_INSNREG01_IN_THRESHOLD(x)	(x)
#define EHCI_OUT_THRESHOLD_WORDS	256
#define EHCI_IN_THRESHOLD_WORDS		16

/* The bits of PORTSC that a write of 1 clears */
#define EHCI_PORTSC_CHANGES                                       \
	(EHCI_PORTSC_CONNECT_CHANGE | EHCI_PORTSC_ENABLE_CHANGE | \
	 EHCI_PORTSC_OVER_CURRENT_CHANGE)

/* OHCI 1.0a section 7.1.1 */
#define OHCI_REG_REVISION 0x00

/* The clock and reset bits ehci_init() turns on, the controller and the PHY */
#define EHCI_PERVASIVE_HOST (PERVASIVE_USB_HOST | PERVASIVE_USB_PHY)

#define EHCI_PHY_TIMEOUT_MS    10
#define EHCI_HALT_TIMEOUT_MS   2 /* 16 microframes, section 2.3.1 */
#define EHCI_RESET_TIMEOUT_MS  100
/* USB 2.0 section 7.1.7.3 and 7.1.7.5 */
#define EHCI_DEBOUNCE_MS       100
#define EHCI_PORT_RESET_MS     50
#define EHCI_RESET_RECOVERY_MS 10

static uint32_t ehci_read(const struct ehci *ehci, uint32_t reg)
{
	return read32(ehci->regs + reg);
}

static void ehci_write(const struct ehci *ehci, uint32_t val, uint32_t reg)
{
	write32(val, ehci->regs + reg);
}

static int ehci_halt_and_reset(const struct ehci *ehci)
{
	ehci_write(ehci, 0, EHCI_REG_USBINTR);
	ehci_write(ehci, 0, EHCI_REG_USBCMD);
	if (!POLL_UNTIL_MS(ehci_read(ehci, EHCI_REG_USBSTS) &
				   EHCI_USBSTS_HALTED,
			   EHCI_HALT_TIMEOUT_MS)) {
		return EHCI_ERROR_TIMEOUT;
	}

	/* Only a halted controller may be reset, section 2.3.1 */
	ehci_write(ehci, EHCI_USBCMD_RESET, EHCI_REG_USBCMD);
	if (!POLL_UNTIL_MS(
		    !(ehci_read(ehci, EHCI_REG_USBCMD) & EHCI_USBCMD_RESET),
		    EHCI_RESET_TIMEOUT_MS)) {
		return EHCI_ERROR_TIMEOUT;
	}

	return 0;
}

int ehci_init(struct ehci *ehci, enum ehci_bus bus)
{
	int ret;

	if (bus < EHCI_BUS_0 || bus >= EHCI_BUS_COUNT)
		return EHCI_ERROR_ARGUMENT;

	memset(ehci, 0, sizeof(*ehci));
	ehci->bus = bus;
	ehci->caps = ehci_bases[bus];

	usb_phy_init(&ehci->phy, bus, USB_PHY_MODE_HOST);

	pervasive_usb_reset_enable(bus, PERVASIVE_USB_PHY);
	pervasive_usb_set_port_control(bus, PERVASIVE_USB_PORT_CONTROL_ON);
	pervasive_usb_reset_enable(bus, PERVASIVE_USB_ALL);
	pervasive_usb_clock_disable(bus, PERVASIVE_USB_ALL);
	usb_phy_set_mode(&ehci->phy, USB_PHY_MODE_HOST);
	pervasive_usb_clock_enable(bus, EHCI_PERVASIVE_HOST);
	pervasive_usb_reset_disable(bus, EHCI_PERVASIVE_HOST);
	if (!POLL_UNTIL_MS(pervasive_usb_phy_ready(bus), EHCI_PHY_TIMEOUT_MS)) {
		usb_phy_park(&ehci->phy);
		return EHCI_ERROR_PHY;
	}
	usb_phy_connect(&ehci->phy, true);

	ehci->regs = ehci->caps + (read32(ehci->caps + EHCI_CAP_REG_CAPLENGTH) &
				   EHCI_CAPLENGTH_MASK);
	ehci->ports =
		EHCI_HCS_N_PORTS(read32(ehci->caps + EHCI_CAP_REG_HCSPARAMS));
	if (ehci->ports > EHCI_MAX_PORTS)
		ehci->ports = EHCI_MAX_PORTS;

	ret = ehci_halt_and_reset(ehci);
	if (ret < 0) {
		usb_phy_connect(&ehci->phy, false);
		usb_phy_park(&ehci->phy);
		return ret;
	}

	ehci_write(ehci,
		   EHCI_INSNREG01_OUT_THRESHOLD(EHCI_OUT_THRESHOLD_WORDS) |
			   EHCI_INSNREG01_IN_THRESHOLD(EHCI_IN_THRESHOLD_WORDS),
		   EHCI_REG_INSNREG01);

	/* Running with no schedules, the root port needs it for a reset */
	ehci_write(ehci, EHCI_USBSTS_ALL, EHCI_REG_USBSTS);
	ehci_write(ehci, EHCI_CONFIGFLAG_ROUTE, EHCI_REG_CONFIGFLAG);
	ehci_write(ehci, EHCI_USBCMD_ITC_8 | EHCI_USBCMD_RUN, EHCI_REG_USBCMD);

	return 0;
}

void ehci_fini(struct ehci *ehci)
{
	for (int port = 0; port < ehci->ports; port++)
		ehci_port_set_power(ehci, port, false);
	ehci_halt_and_reset(ehci);
	ehci_write(ehci, 0, EHCI_REG_CONFIGFLAG);
	usb_phy_connect(&ehci->phy, false);
	usb_phy_park(&ehci->phy);
}

void ehci_get_info(const struct ehci *ehci, struct ehci_info *info)
{
	const uint32_t caplength = read32(ehci->caps + EHCI_CAP_REG_CAPLENGTH);
	const uint32_t hcs = read32(ehci->caps + EHCI_CAP_REG_HCSPARAMS);
	const uint32_t hcc = read32(ehci->caps + EHCI_CAP_REG_HCCPARAMS);

	info->version = caplength >> EHCI_HCIVERSION_SHIFT;
	info->ports = EHCI_HCS_N_PORTS(hcs);
	info->companions = EHCI_HCS_N_CC(hcs);
	info->ports_per_companion = EHCI_HCS_N_PCC(hcs);
	info->port_power_control = hcs & EHCI_HCS_PPC;
	info->addressing_64bit = hcc & EHCI_HCC_64BIT;
	info->programmable_frame_list = hcc & EHCI_HCC_PROGRAMMABLE;
	info->async_park = hcc & EHCI_HCC_ASYNC_PARK;
	info->isochronous_threshold = EHCI_HCC_IST(hcc);
	info->hcsparams = hcs;
	info->hccparams = hcc;
	info->ohci_revision =
		read32(ehci->caps + EHCI_OHCI_OFFSET + OHCI_REG_REVISION);
}

uint32_t ehci_port_status(const struct ehci *ehci, int port)
{
	return ehci_read(ehci, EHCI_REG_PORTSC(port));
}

/* Change some bits of PORTSC without clearing the change bits */
static void ehci_port_update(const struct ehci *ehci, int port, uint32_t clear,
			     uint32_t set)
{
	uint32_t val = ehci_port_status(ehci, port);

	val &= ~(EHCI_PORTSC_CHANGES | clear);
	ehci_write(ehci, val | set, EHCI_REG_PORTSC(port));
}

static void ehci_port_set_state(struct ehci_port *p, enum ehci_port_state state)
{
	p->state = state;
	p->since_us = timer_get_us();
}

void ehci_port_set_power(struct ehci *ehci, int port, bool on)
{
	if (on) {
		ehci_port_update(ehci, port, 0, EHCI_PORTSC_POWER);
		ehci_port_set_state(&ehci->port[port], EHCI_PORT_EMPTY);
	} else {
		ehci_port_update(ehci, port,
				 EHCI_PORTSC_POWER | EHCI_PORTSC_ENABLE, 0);
		ehci_port_set_state(&ehci->port[port], EHCI_PORT_OFF);
	}
}

/* Hand the port to the OHCI companion, it gets it back on a disconnect */
static void ehci_port_to_companion(struct ehci *ehci, int port)
{
	ehci_port_update(ehci, port, 0, EHCI_PORTSC_OWNER);
	ehci_port_set_state(&ehci->port[port], EHCI_PORT_COMPANION);
}

/* After the debounce: low speed goes to the companion, the others get a reset */
static void ehci_port_debounced(struct ehci *ehci, int port, uint32_t status)
{
	ehci->port[port].connects++;

	/* A K state is a low speed device, section 2.3.9 */
	if ((status & EHCI_PORTSC_LINE_MASK) >> EHCI_PORTSC_LINE_SHIFT ==
	    EHCI_LINE_K) {
		ehci_port_to_companion(ehci, port);
		return;
	}

	ehci_port_update(ehci, port, EHCI_PORTSC_ENABLE, EHCI_PORTSC_RESET);
	ehci_port_set_state(&ehci->port[port], EHCI_PORT_RESETTING);
}

/* After the recovery: only a high speed device leaves the port enabled */
static void ehci_port_recovered(struct ehci *ehci, int port, uint32_t status)
{
	if (status & EHCI_PORTSC_RESET)
		ehci_port_set_state(&ehci->port[port], EHCI_PORT_ERROR);
	else if (status & EHCI_PORTSC_ENABLE)
		ehci_port_set_state(&ehci->port[port], EHCI_PORT_ENABLED);
	else
		ehci_port_to_companion(ehci, port);
}

enum ehci_port_state ehci_port_poll(struct ehci *ehci, int port)
{
	struct ehci_port *p = &ehci->port[port];
	const uint32_t status = ehci_port_status(ehci, port);
	const uint32_t elapsed_us = timer_get_us() - p->since_us;

	/*
	 * Once a device is seen, it going away or coming again ends whatever
	 * the port was doing. The companion gets the port back on its own.
	 */
	if (p->state >= EHCI_PORT_DEBOUNCE && p->state != EHCI_PORT_COMPANION &&
	    (!(status & EHCI_PORTSC_CONNECT) ||
	     (status & EHCI_PORTSC_CONNECT_CHANGE))) {
		ehci_port_update(ehci, port, EHCI_PORTSC_RESET,
				 EHCI_PORTSC_CHANGES);
		ehci_port_set_state(p, status & EHCI_PORTSC_CONNECT
					       ? EHCI_PORT_DEBOUNCE
					       : EHCI_PORT_EMPTY);
		return p->state;
	}

	switch (p->state) {
	case EHCI_PORT_EMPTY:
		if (status & EHCI_PORTSC_CONNECT) {
			ehci_port_update(ehci, port, 0, EHCI_PORTSC_CHANGES);
			ehci_port_set_state(p, EHCI_PORT_DEBOUNCE);
		}
		break;
	case EHCI_PORT_DEBOUNCE:
		if (elapsed_us >= EHCI_DEBOUNCE_MS * 1000)
			ehci_port_debounced(ehci, port, status);
		break;
	case EHCI_PORT_RESETTING:
		if (elapsed_us >= EHCI_PORT_RESET_MS * 1000) {
			ehci_port_update(ehci, port, EHCI_PORTSC_RESET, 0);
			ehci_port_set_state(p, EHCI_PORT_RECOVERY);
		}
		break;
	case EHCI_PORT_RECOVERY:
		/* The reset ends within 2 ms, section 2.3.9 */
		if (elapsed_us >= EHCI_RESET_RECOVERY_MS * 1000)
			ehci_port_recovered(ehci, port, status);
		break;
	case EHCI_PORT_COMPANION:
		if (!(status & EHCI_PORTSC_OWNER)) {
			ehci_port_update(ehci, port, 0, EHCI_PORTSC_CHANGES);
			ehci_port_set_state(p, EHCI_PORT_EMPTY);
		}
		break;
	case EHCI_PORT_OFF:
	case EHCI_PORT_ENABLED:
	case EHCI_PORT_ERROR:
		break;
	}

	return p->state;
}
