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
#define EHCI_REG_USBCMD	       0x00
#define EHCI_REG_USBSTS	       0x04
#define EHCI_REG_USBINTR       0x08
#define EHCI_REG_ASYNCLISTADDR 0x18
#define EHCI_REG_CONFIGFLAG    0x40
#define EHCI_REG_PORTSC(n)     (0x44 + 4 * (n))

#define EHCI_USBCMD_RUN		  BIT(0)
#define EHCI_USBCMD_RESET	  BIT(1)
#define EHCI_USBCMD_ASYNC	  BIT(5)
#define EHCI_USBCMD_ASYNC_ADVANCE BIT(6)
/* The interrupt threshold, 8 microframes is the default */
#define EHCI_USBCMD_ITC_8	  (8 << 16)

#define EHCI_USBSTS_ASYNC_ADVANCE BIT(5)
#define EHCI_USBSTS_HALTED	  BIT(12)
#define EHCI_USBSTS_ALL		  0x3F /* Write 1 to clear */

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

/* The next pointers of queue heads and transfer descriptors */
#define EHCI_LINK_END BIT(0)
#define EHCI_LINK_QH  (1 << 1)

/* Queue head characteristics and capabilities, EHCI 1.0 section 3.6 */
#define EHCI_QH_ADDRESS(x)    (x)
#define EHCI_QH_ENDPOINT(x)   ((x) << 8)
#define EHCI_QH_HIGH_SPEED    (2 << 12)
#define EHCI_QH_QTD_TOGGLE    BIT(14) /* The toggle is in the qTDs */
#define EHCI_QH_HEAD	      BIT(15)
#define EHCI_QH_MAX_PACKET(x) ((x) << 16)
#define EHCI_QH_NAK_RELOAD(x) ((x) << 28)
#define EHCI_QH_MULT(x)	      ((x) << 30) /* Packets per microframe */

/* The token of a transfer descriptor, EHCI 1.0 section 3.5.3 */
#define EHCI_TOKEN_BUFFER_ERROR	 BIT(5)
#define EHCI_TOKEN_BABBLE	 BIT(4)
#define EHCI_TOKEN_HALTED	 BIT(6)
#define EHCI_TOKEN_ACTIVE	 BIT(7)
#define EHCI_TOKEN_OUT		 (0 << 8)
#define EHCI_TOKEN_IN		 (1 << 8)
#define EHCI_TOKEN_SETUP	 (2 << 8)
#define EHCI_TOKEN_TRIES(x)	 ((x) << 10)
#define EHCI_TOKEN_TRIES_LEFT(x) (((x) >> 10) & 3)
#define EHCI_TOKEN_SIZE(x)	 ((x) << 16)
#define EHCI_TOKEN_SIZE_LEFT(x)	 (((x) >> 16) & 0x7FFF)
#define EHCI_TOKEN_DATA1	 BIT(31)

#define EHCI_TRIES	     3
#define EHCI_NAK_RELOAD	     4
#define EHCI_PAGE_SIZE	     4096
#define EHCI_MAX_ADDRESS     127
#define EHCI_BULK_MAX_PACKET 512 /* At high speed, USB 2.0 section 5.8.3 */

/* OHCI 1.0a section 7.1.1 */
#define OHCI_REG_REVISION 0x00

/* The clock and reset bits ehci_init() turns on, the controller and the PHY */
#define EHCI_PERVASIVE_HOST (PERVASIVE_USB_HOST | PERVASIVE_USB_PHY)

#define EHCI_PHY_TIMEOUT_MS	10
#define EHCI_HALT_TIMEOUT_MS	2 /* 16 microframes, section 2.3.1 */
#define EHCI_RESET_TIMEOUT_MS	100
#define EHCI_ADVANCE_TIMEOUT_MS 10
/* USB 2.0 section 7.1.7.3 and 7.1.7.5 */
#define EHCI_DEBOUNCE_MS	100
#define EHCI_PORT_RESET_MS	50
#define EHCI_RESET_RECOVERY_MS	10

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

static uint32_t ehci_dma_address(const volatile void *ptr)
{
	return (uintptr_t)ptr;
}

/* A schedule needs a queue head to start from, it moves no data */
static void ehci_init_schedule(struct ehci *ehci)
{
	struct ehci_qh *head = &ehci->head;

	head->next = ehci_dma_address(head) | EHCI_LINK_QH;
	head->characteristics = EHCI_QH_HEAD | EHCI_QH_HIGH_SPEED;
	head->capabilities = EHCI_QH_MULT(1);
	head->next_qtd = EHCI_LINK_END;
	head->alt_next_qtd = EHCI_LINK_END;
	head->token = EHCI_TOKEN_HALTED;
	dsb();
	ehci_write(ehci, ehci_dma_address(head), EHCI_REG_ASYNCLISTADDR);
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

	ehci_init_schedule(ehci);

	/* The root port needs a running controller for a reset too */
	ehci_write(ehci, EHCI_USBSTS_ALL, EHCI_REG_USBSTS);
	ehci_write(ehci, EHCI_CONFIGFLAG_ROUTE, EHCI_REG_CONFIGFLAG);
	ehci_write(ehci,
		   EHCI_USBCMD_ITC_8 | EHCI_USBCMD_ASYNC | EHCI_USBCMD_RUN,
		   EHCI_REG_USBCMD);

	return 0;
}

void ehci_fini(struct ehci *ehci)
{
	for (int port = 0; port < ehci->ports; port++)
		ehci_port_set_power(ehci, port, false);
	ehci_halt_and_reset(ehci);
	ehci->pipes = nullptr;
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

/* Put a pipe right after the head, the controller may be reading the list */
static void ehci_pipe_link(struct ehci_pipe *pipe)
{
	struct ehci *ehci = pipe->ehci;

	pipe->next = ehci->pipes;
	pipe->qh.next = ehci->head.next;
	dsb();
	write32(ehci_dma_address(&pipe->qh) | EHCI_LINK_QH, &ehci->head.next);
	dsb();
	ehci->pipes = pipe;
}

/*
 * Take a pipe off the list and wait until the controller let go of it,
 * section 4.8.2. If it never does, stop the controller, so that the memory of
 * the pipe and its buffer are free in any case.
 */
static int ehci_pipe_unlink(struct ehci_pipe *pipe)
{
	struct ehci *ehci = pipe->ehci;
	struct ehci_pipe **link = &ehci->pipes;
	struct ehci_qh *before = &ehci->head;

	while (*link && *link != pipe) {
		before = &(*link)->qh;
		link = &(*link)->next;
	}
	if (!*link)
		return EHCI_ERROR_ARGUMENT;

	*link = pipe->next;
	write32(pipe->qh.next, &before->next);
	dsb();

	ehci_write(ehci, EHCI_USBSTS_ASYNC_ADVANCE, EHCI_REG_USBSTS);
	ehci_write(ehci,
		   ehci_read(ehci, EHCI_REG_USBCMD) | EHCI_USBCMD_ASYNC_ADVANCE,
		   EHCI_REG_USBCMD);
	if (!POLL_UNTIL_MS(ehci_read(ehci, EHCI_REG_USBSTS) &
				   EHCI_USBSTS_ASYNC_ADVANCE,
			   EHCI_ADVANCE_TIMEOUT_MS)) {
		ehci_halt_and_reset(ehci);
		return EHCI_ERROR_TIMEOUT;
	}
	ehci_write(ehci, EHCI_USBSTS_ASYNC_ADVANCE, EHCI_REG_USBSTS);

	return 0;
}

int ehci_pipe_open(struct ehci *ehci, struct ehci_pipe *pipe, uint8_t address,
		   uint8_t endpoint, uint8_t attributes, uint16_t max_packet)
{
	const uint8_t type = attributes & USB_ENDPOINT_XFER_MASK;
	const bool control = type == USB_ENDPOINT_XFER_CONTROL;

	if (address > EHCI_MAX_ADDRESS)
		return EHCI_ERROR_ARGUMENT;
	if (!control && type != USB_ENDPOINT_XFER_BULK)
		return EHCI_ERROR_ARGUMENT;
	if (max_packet !=
	    (control ? USB_MAX_PACKET_SIZE0_HS : EHCI_BULK_MAX_PACKET)) {
		return EHCI_ERROR_ARGUMENT;
	}

	memset(pipe, 0, sizeof(*pipe));
	pipe->ehci = ehci;
	pipe->type = type;
	pipe->in = endpoint & USB_DIR_IN;
	pipe->max_packet = max_packet;

	pipe->qh.characteristics =
		EHCI_QH_ADDRESS(address) |
		EHCI_QH_ENDPOINT(endpoint & USB_ENDPOINT_NUMBER_MASK) |
		EHCI_QH_HIGH_SPEED | EHCI_QH_MAX_PACKET(max_packet) |
		EHCI_QH_NAK_RELOAD(EHCI_NAK_RELOAD);
	if (control)
		pipe->qh.characteristics |= EHCI_QH_QTD_TOGGLE;
	pipe->qh.capabilities = EHCI_QH_MULT(1);
	pipe->qh.next_qtd = EHCI_LINK_END;
	pipe->qh.alt_next_qtd = EHCI_LINK_END;
	ehci_pipe_link(pipe);

	return 0;
}

int ehci_pipe_close(struct ehci_pipe *pipe)
{
	pipe->busy = false;
	return ehci_pipe_unlink(pipe);
}

/* Fill in one descriptor, the last one so far. An IN token writes to buf. */
static void ehci_pipe_add_qtd(struct ehci_pipe *pipe, uint32_t token,
			      /* cppcheck-suppress constParameterPointer */
			      void *buf, uint32_t size)
{
	struct ehci_qtd *qtd = &pipe->qtd[pipe->qtds];
	const uint32_t address = ehci_dma_address(buf);

	qtd->next = EHCI_LINK_END;
	qtd->alt_next = EHCI_LINK_END;
	qtd->token = token | EHCI_TOKEN_SIZE(size) |
		     EHCI_TOKEN_TRIES(EHCI_TRIES) | EHCI_TOKEN_ACTIVE;
	qtd->buffer[0] = address;
	for (size_t i = 1; i < ARRAY_SIZE(qtd->buffer); i++) {
		qtd->buffer[i] =
			(address & ~(EHCI_PAGE_SIZE - 1)) + i * EHCI_PAGE_SIZE;
	}

	if (pipe->qtds > 0)
		qtd[-1].next = ehci_dma_address(qtd);
	pipe->qtds++;
}

/*
 * Bring the queue of a finished transfer back to idle, at DATA0. A failed one
 * still points to its next stage, so end the queue before the halt.
 */
static void ehci_pipe_idle(struct ehci_pipe *pipe)
{
	write32(EHCI_LINK_END, &pipe->qh.next_qtd);
	write32(EHCI_LINK_END, &pipe->qh.alt_next_qtd);
	dsb();
	write32(0, &pipe->qh.token);
	dsb();
}

/* Hand the descriptors to the controller, the queue is idle until then */
static void ehci_pipe_run(struct ehci_pipe *pipe)
{
	pipe->busy = true;
	pipe->result = EHCI_ERROR_BUSY;
	dsb();
	write32(ehci_dma_address(&pipe->qtd[0]), &pipe->qh.next_qtd);
	dsb();
}

int ehci_control_start(struct ehci_pipe *pipe, const struct usb_setup *setup,
		       void *buf)
{
	const bool in = setup->request_type & USB_DIR_IN;
	const uint32_t size = setup->length;

	if (pipe->type != USB_ENDPOINT_XFER_CONTROL ||
	    size > EHCI_MAX_TRANSFER || (size > 0 && !buf)) {
		return EHCI_ERROR_ARGUMENT;
	}
	if (pipe->busy)
		return EHCI_ERROR_BUSY;

	/* A new SETUP ends the halt of a failed transfer */
	ehci_pipe_idle(pipe);

	pipe->setup = *setup;
	pipe->qtds = 0;
	pipe->size = size;
	pipe->data_qtd = -1;
	ehci_pipe_add_qtd(pipe, EHCI_TOKEN_SETUP, &pipe->setup,
			  sizeof(pipe->setup));
	if (size > 0) {
		pipe->data_qtd = pipe->qtds;
		ehci_pipe_add_qtd(pipe,
				  (in ? EHCI_TOKEN_IN : EHCI_TOKEN_OUT) |
					  EHCI_TOKEN_DATA1,
				  buf, size);
	}
	/* The status stage goes the other way */
	ehci_pipe_add_qtd(pipe,
			  (in && size > 0 ? EHCI_TOKEN_OUT : EHCI_TOKEN_IN) |
				  EHCI_TOKEN_DATA1,
			  nullptr, 0);
	/* A short data stage goes on with the status stage too */
	if (size > 0) {
		pipe->qtd[pipe->data_qtd].alt_next =
			pipe->qtd[pipe->data_qtd].next;
	}
	ehci_pipe_run(pipe);

	return 0;
}

int ehci_bulk_start(struct ehci_pipe *pipe, void *buf, uint32_t size)
{
	if (pipe->type != USB_ENDPOINT_XFER_BULK || size > EHCI_MAX_TRANSFER ||
	    (size > 0 && !buf)) {
		return EHCI_ERROR_ARGUMENT;
	}
	if (pipe->busy)
		return EHCI_ERROR_BUSY;
	if (read32(&pipe->qh.token) & EHCI_TOKEN_HALTED)
		return EHCI_ERROR_STALL;

	pipe->qtds = 0;
	pipe->size = size;
	pipe->data_qtd = 0;
	ehci_pipe_add_qtd(pipe, pipe->in ? EHCI_TOKEN_IN : EHCI_TOKEN_OUT, buf,
			  size);
	ehci_pipe_run(pipe);

	return 0;
}

/* Why a transfer halted, section 4.15.1.1 */
static int ehci_token_error(uint32_t token)
{
	if (token & EHCI_TOKEN_BABBLE)
		return EHCI_ERROR_BABBLE;
	if (token & EHCI_TOKEN_BUFFER_ERROR)
		return EHCI_ERROR_MEMORY;
	if (EHCI_TOKEN_TRIES_LEFT(token) == 0)
		return EHCI_ERROR_TRANSFER;
	return EHCI_ERROR_STALL;
}

int ehci_pipe_done(struct ehci_pipe *pipe)
{
	int result = pipe->size;

	if (!pipe->busy)
		return pipe->result;

	for (int i = 0; i < pipe->qtds; i++) {
		const uint32_t token = read32(&pipe->qtd[i].token);

		if (token & EHCI_TOKEN_ACTIVE)
			return EHCI_ERROR_BUSY;
		if (token & EHCI_TOKEN_HALTED) {
			result = ehci_token_error(token);
			break;
		}
		if (i == pipe->data_qtd)
			result -= EHCI_TOKEN_SIZE_LEFT(token);
	}
	/* The queue head is written after the descriptor */
	if (read32(&pipe->qh.token) & EHCI_TOKEN_ACTIVE)
		return EHCI_ERROR_BUSY;

	/* The data in memory is what the descriptors say from here on */
	dmb();
	pipe->busy = false;
	pipe->result = result;

	return result;
}

int ehci_pipe_abort(struct ehci_pipe *pipe)
{
	int ret;

	if (!pipe->busy)
		return 0;

	pipe->busy = false;
	pipe->result = EHCI_ERROR_TIMEOUT;
	ret = ehci_pipe_unlink(pipe);
	if (ret < 0)
		return ret;

	/* The next packet keeps its toggle */
	pipe->qh.token &= EHCI_TOKEN_DATA1;
	pipe->qh.next_qtd = EHCI_LINK_END;
	pipe->qh.alt_next_qtd = EHCI_LINK_END;
	ehci_pipe_link(pipe);

	return 0;
}

int ehci_pipe_clear_halt(struct ehci_pipe *pipe)
{
	if (pipe->busy)
		return EHCI_ERROR_BUSY;

	ehci_pipe_idle(pipe);

	return 0;
}

/* Wait for the transfer that belongs to a call that started at start_us */
static int ehci_pipe_wait(struct ehci_pipe *pipe, uint32_t start_us,
			  uint32_t timeout_us)
{
	int ret;

	while ((ret = ehci_pipe_done(pipe)) == EHCI_ERROR_BUSY) {
		if (timer_get_us() - start_us > timeout_us) {
			ehci_pipe_abort(pipe);
			return EHCI_ERROR_TIMEOUT;
		}
	}

	return ret;
}

int ehci_control(struct ehci_pipe *pipe, const struct usb_setup *setup,
		 void *buf, uint32_t timeout_us)
{
	const uint32_t start = timer_get_us();
	const int ret = ehci_control_start(pipe, setup, buf);

	if (ret < 0)
		return ret;
	return ehci_pipe_wait(pipe, start, timeout_us);
}

int ehci_bulk(struct ehci_pipe *pipe, void *buf, uint32_t size,
	      uint32_t timeout_us)
{
	const uint32_t start = timer_get_us();
	uint8_t *bytes = buf;
	uint32_t moved = 0;

	do {
		uint32_t n = size - moved;
		int ret;

		if (n > EHCI_MAX_TRANSFER)
			n = EHCI_MAX_TRANSFER;
		ret = ehci_bulk_start(pipe, bytes + moved, n);
		if (ret == 0)
			ret = ehci_pipe_wait(pipe, start, timeout_us);
		if (ret < 0)
			return ret;
		moved += ret;
		if ((uint32_t)ret < n)
			break;
	} while (moved < size);

	return moved;
}
