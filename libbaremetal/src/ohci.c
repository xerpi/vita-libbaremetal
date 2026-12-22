/* SPDX-License-Identifier: MIT */
#include "ohci.h"
#include "libc.h"
#include "timer.h"
#include "utils.h"

/* Operational registers, OHCI 1.0a section 7 */
#define OHCI_REG_CONTROL	   0x04
#define OHCI_REG_COMMAND_STATUS	   0x08
#define OHCI_REG_INTERRUPT_STATUS  0x0C
#define OHCI_REG_INTERRUPT_DISABLE 0x14
#define OHCI_REG_HCCA		   0x18
#define OHCI_REG_CONTROL_HEAD	   0x20
#define OHCI_REG_CONTROL_CURRENT   0x24
#define OHCI_REG_BULK_HEAD	   0x28
#define OHCI_REG_BULK_CURRENT	   0x2C
#define OHCI_REG_FRAME_INTERVAL	   0x34
#define OHCI_REG_FRAME_NUMBER	   0x3C
#define OHCI_REG_PERIODIC_START	   0x40
#define OHCI_REG_LS_THRESHOLD	   0x44
#define OHCI_REG_RH_DESCRIPTOR_A   0x48
#define OHCI_REG_RH_STATUS	   0x50
#define OHCI_REG_RH_PORT_STATUS(n) (0x54 + 4 * (n))

#define OHCI_CONTROL_RATIO_4_1	 (3 << 0) /* Control over bulk packets */
#define OHCI_CONTROL_PERIODIC	 BIT(2)
#define OHCI_CONTROL_CONTROL	 BIT(4)
#define OHCI_CONTROL_BULK	 BIT(5)
#define OHCI_CONTROL_RESET	 (0 << 6)
#define OHCI_CONTROL_OPERATIONAL (2 << 6)

#define OHCI_COMMAND_RESET	    BIT(0)
#define OHCI_COMMAND_CONTROL_FILLED BIT(1)
#define OHCI_COMMAND_BULK_FILLED    BIT(2)

#define OHCI_INTERRUPT_ALL 0xC000007F

/* 12000 bit times in a frame, counted from 0 */
#define OHCI_FRAME_INTERVAL	   0x2EDF
#define OHCI_FRAME_INTERVAL_TOGGLE BIT(31)
/* The largest packet a frame has room for, in bits, section 5.4 */
#define OHCI_FRAME_LARGEST_PACKET  (((OHCI_FRAME_INTERVAL - 210) * 6 / 7) << 16)
/* The periodic endpoints get 90 % of a frame */
#define OHCI_PERIODIC_START	   (OHCI_FRAME_INTERVAL * 9 / 10)
/* Bit times a low speed packet needs, the reset value */
#define OHCI_LS_THRESHOLD	   0x628

#define OHCI_RH_A_PORTS(x)	 ((x) & 0xFF)
#define OHCI_RH_STATUS_POWER_ON	 BIT(16)
#define OHCI_RH_STATUS_POWER_OFF BIT(0)

/* HcRhPortStatus as it is written, a 0 changes nothing */
#define OHCI_PORT_SET_RESET   BIT(4)
#define OHCI_PORT_SET_POWER   BIT(8)
#define OHCI_PORT_CLEAR_POWER BIT(9)
#define OHCI_PORT_CHANGES     0x001F0000

/* Endpoint descriptors, section 4.2.2 */
#define OHCI_ED_ADDRESS(x)    (x)
#define OHCI_ED_ENDPOINT(x)   ((x) << 7)
#define OHCI_ED_OUT	      (1 << 11)
#define OHCI_ED_IN	      (2 << 11)
#define OHCI_ED_LOW_SPEED     BIT(13)
#define OHCI_ED_SKIP	      BIT(14)
#define OHCI_ED_MAX_PACKET(x) ((x) << 16)
#define OHCI_ED_HALTED	      BIT(0) /* In head */
#define OHCI_ED_CARRY	      BIT(1) /* In head, the next one is DATA1 */
#define OHCI_ED_HEAD_MASK     (~0xFu)

/* Transfer descriptors, section 4.3.1.2 */
#define OHCI_TD_SHORT_OK     BIT(18)
#define OHCI_TD_SETUP	     (0 << 19)
#define OHCI_TD_OUT	     (1 << 19)
#define OHCI_TD_IN	     (2 << 19)
#define OHCI_TD_NO_INTERRUPT (7 << 21)
#define OHCI_TD_DATA0	     (2 << 24) /* Without these it is the ED one */
#define OHCI_TD_DATA1	     (3 << 24)
#define OHCI_TD_CODE(x)	     ((x) >> 28)
#define OHCI_TD_NOT_ACCESSED (0xFu << 28)

/* Completion codes, section 4.3.3 */
#define OHCI_CODE_OK		  0x0
#define OHCI_CODE_STALL		  0x4
#define OHCI_CODE_DATA_OVERRUN	  0x8
#define OHCI_CODE_BUFFER_OVERRUN  0xC
#define OHCI_CODE_BUFFER_UNDERRUN 0xD
#define OHCI_CODE_PENDING	  0xE /* And 0xF */

#define OHCI_MAX_ADDRESS   127
#define OHCI_MAX_PACKET	   64 /* Of all but the isochronous endpoints */
#define OHCI_MAX_LS_PACKET 8

#define OHCI_RESET_TIMEOUT_MS  1 /* It takes 10 us, section 7.1.3 */
#define OHCI_FRAME_TIMEOUT_MS  5
/* USB 2.0 section 7.1.7.3 and 7.1.7.5 */
#define OHCI_DEBOUNCE_MS       100
#define OHCI_PORT_RESET_MS     50
#define OHCI_RESET_END_MS      100
#define OHCI_RESET_RECOVERY_MS 10

static uint32_t ohci_read(const struct ohci *ohci, uint32_t reg)
{
	return read32(ohci->regs + reg);
}

static void ohci_write(const struct ohci *ohci, uint32_t val, uint32_t reg)
{
	write32(val, ohci->regs + reg);
}

static uint32_t ohci_dma_address(const volatile void *ptr)
{
	return (uintptr_t)ptr;
}

/* Leaves the controller with the bus in reset and every list off */
static int ohci_reset(const struct ohci *ohci)
{
	ohci_write(ohci, OHCI_INTERRUPT_ALL, OHCI_REG_INTERRUPT_DISABLE);
	ohci_write(ohci, OHCI_CONTROL_RESET, OHCI_REG_CONTROL);
	ohci_write(ohci, OHCI_COMMAND_RESET, OHCI_REG_COMMAND_STATUS);
	if (!POLL_UNTIL_MS(!(ohci_read(ohci, OHCI_REG_COMMAND_STATUS) &
			     OHCI_COMMAND_RESET),
			   OHCI_RESET_TIMEOUT_MS)) {
		return USB_ERROR_TIMEOUT;
	}
	/* The reset leaves the bus suspended */
	ohci_write(ohci, OHCI_CONTROL_RESET, OHCI_REG_CONTROL);

	return 0;
}

int ohci_init(struct ohci *ohci, const struct ehci *ehci)
{
	uint32_t toggle;
	int ret;

	memset(ohci, 0, sizeof(*ohci));
	ohci->regs = ehci->caps + EHCI_COMPANION_OFFSET;

	ret = ohci_reset(ohci);
	if (ret < 0)
		return ret;

	dsb();
	ohci_write(ohci, ohci_dma_address(&ohci->hcca), OHCI_REG_HCCA);
	ohci_write(ohci, 0, OHCI_REG_CONTROL_HEAD);
	ohci_write(ohci, 0, OHCI_REG_BULK_HEAD);
	/* The toggle has to change with the interval, section 7.3.1 */
	toggle = ~ohci_read(ohci, OHCI_REG_FRAME_INTERVAL) &
		 OHCI_FRAME_INTERVAL_TOGGLE;
	ohci_write(ohci,
		   toggle | OHCI_FRAME_LARGEST_PACKET | OHCI_FRAME_INTERVAL,
		   OHCI_REG_FRAME_INTERVAL);
	ohci_write(ohci, OHCI_PERIODIC_START, OHCI_REG_PERIODIC_START);
	ohci_write(ohci, OHCI_LS_THRESHOLD, OHCI_REG_LS_THRESHOLD);
	ohci_write(ohci, ohci_read(ohci, OHCI_REG_INTERRUPT_STATUS),
		   OHCI_REG_INTERRUPT_STATUS);
	ohci_write(ohci,
		   OHCI_CONTROL_RATIO_4_1 | OHCI_CONTROL_PERIODIC |
			   OHCI_CONTROL_CONTROL | OHCI_CONTROL_BULK |
			   OHCI_CONTROL_OPERATIONAL,
		   OHCI_REG_CONTROL);

	ohci->ports =
		OHCI_RH_A_PORTS(ohci_read(ohci, OHCI_REG_RH_DESCRIPTOR_A));
	if (ohci->ports > OHCI_MAX_PORTS)
		ohci->ports = OHCI_MAX_PORTS;
	/* One of the two does it, by how the power is switched */
	ohci_write(ohci, OHCI_RH_STATUS_POWER_ON, OHCI_REG_RH_STATUS);
	for (int port = 0; port < ohci->ports; port++) {
		ohci_write(ohci, OHCI_PORT_SET_POWER,
			   OHCI_REG_RH_PORT_STATUS(port));
		ohci->port[port].state = OHCI_PORT_EMPTY;
	}

	return 0;
}

void ohci_fini(struct ohci *ohci)
{
	for (int port = 0; port < ohci->ports; port++) {
		ohci_write(ohci, OHCI_PORT_CLEAR_POWER,
			   OHCI_REG_RH_PORT_STATUS(port));
		ohci->port[port].state = OHCI_PORT_OFF;
	}
	ohci_write(ohci, OHCI_RH_STATUS_POWER_OFF, OHCI_REG_RH_STATUS);
	ohci_reset(ohci);
	ohci->control = nullptr;
	ohci->bulk = nullptr;
	ohci->interrupt = nullptr;
}

uint32_t ohci_port_status(const struct ohci *ohci, int port)
{
	return ohci_read(ohci, OHCI_REG_RH_PORT_STATUS(port));
}

static void ohci_port_set_state(struct ohci_port *p, enum ohci_port_state state)
{
	p->state = state;
	p->since_us = timer_get_us();
}

/*
 * One reset of the root hub takes 10 ms and a root port needs 50 ms, so start
 * another until that time is over
 */
static void ohci_port_resetting(struct ohci *ohci, int port, uint32_t status,
				uint32_t elapsed_us)
{
	struct ohci_port *p = &ohci->port[port];

	if (status & OHCI_PORT_STATUS_RESET) {
		if (elapsed_us >= OHCI_RESET_END_MS * 1000)
			ohci_port_set_state(p, OHCI_PORT_ERROR);
		return;
	}

	if (elapsed_us < OHCI_PORT_RESET_MS * 1000) {
		ohci_write(ohci,
			   OHCI_PORT_STATUS_RESET_CHANGE | OHCI_PORT_SET_RESET,
			   OHCI_REG_RH_PORT_STATUS(port));
		return;
	}

	ohci_write(ohci, OHCI_PORT_STATUS_RESET_CHANGE,
		   OHCI_REG_RH_PORT_STATUS(port));
	ohci_port_set_state(p, OHCI_PORT_RECOVERY);
}

enum ohci_port_state ohci_port_poll(struct ohci *ohci, int port)
{
	struct ohci_port *p = &ohci->port[port];
	const uint32_t status = ohci_port_status(ohci, port);
	const uint32_t elapsed_us = timer_get_us() - p->since_us;

	/* As in ehci_port_poll(), a device that goes or comes starts over */
	if (p->state >= OHCI_PORT_DEBOUNCE &&
	    (!(status & OHCI_PORT_STATUS_CONNECT) ||
	     (status & OHCI_PORT_STATUS_CONNECT_CHANGE))) {
		ohci_write(ohci, OHCI_PORT_CHANGES,
			   OHCI_REG_RH_PORT_STATUS(port));
		ohci_port_set_state(p, status & OHCI_PORT_STATUS_CONNECT
					       ? OHCI_PORT_DEBOUNCE
					       : OHCI_PORT_EMPTY);
		return p->state;
	}

	switch (p->state) {
	case OHCI_PORT_EMPTY:
		if (status & OHCI_PORT_STATUS_CONNECT) {
			ohci_write(ohci, OHCI_PORT_CHANGES,
				   OHCI_REG_RH_PORT_STATUS(port));
			ohci_port_set_state(p, OHCI_PORT_DEBOUNCE);
		}
		break;
	case OHCI_PORT_DEBOUNCE:
		if (elapsed_us >= OHCI_DEBOUNCE_MS * 1000) {
			p->connects++;
			ohci_write(ohci, OHCI_PORT_SET_RESET,
				   OHCI_REG_RH_PORT_STATUS(port));
			ohci_port_set_state(p, OHCI_PORT_RESETTING);
		}
		break;
	case OHCI_PORT_RESETTING:
		ohci_port_resetting(ohci, port, status, elapsed_us);
		break;
	case OHCI_PORT_RECOVERY:
		if (elapsed_us >= OHCI_RESET_RECOVERY_MS * 1000) {
			p->low_speed = status & OHCI_PORT_STATUS_LOW_SPEED;
			ohci_port_set_state(p, status & OHCI_PORT_STATUS_ENABLE
						       ? OHCI_PORT_ENABLED
						       : OHCI_PORT_ERROR);
		}
		break;
	case OHCI_PORT_OFF:
	case OHCI_PORT_ENABLED:
	case OHCI_PORT_ERROR:
		break;
	}

	return p->state;
}

/*
 * Wait for the next frame. A list that was turned off or an endpoint that is
 * skipped is out of the controller's hands from then on. If there is none,
 * stop the controller, so that the memory is free in any case.
 */
static int ohci_wait_frame(const struct ohci *ohci)
{
	const uint32_t frame = ohci_read(ohci, OHCI_REG_FRAME_NUMBER);

	if (!POLL_UNTIL_MS(ohci_read(ohci, OHCI_REG_FRAME_NUMBER) != frame,
			   OHCI_FRAME_TIMEOUT_MS)) {
		ohci_reset(ohci);
		return USB_ERROR_TIMEOUT;
	}

	return 0;
}

static struct ohci_pipe **ohci_pipe_list(const struct ohci_pipe *pipe)
{
	switch (pipe->type) {
	case USB_ENDPOINT_XFER_CONTROL:
		return &pipe->ohci->control;
	case USB_ENDPOINT_XFER_BULK:
		return &pipe->ohci->bulk;
	default:
		return &pipe->ohci->interrupt;
	}
}

/*
 * Every frame starts at the first interrupt endpoint that is due. The periods
 * are powers of two and the longest is first, so all after it are due too.
 */
static void ohci_update_slots(struct ohci *ohci)
{
	for (size_t slot = 0; slot < OHCI_INTERRUPT_SLOTS; slot++) {
		const struct ohci_pipe *pipe = ohci->interrupt;

		while (pipe && slot % pipe->period != 0)
			pipe = pipe->next;
		write32(pipe ? ohci_dma_address(&pipe->ed) : 0,
			&ohci->hcca.interrupt[slot]);
	}
	dsb();
}

/* Point the hardware at the first pipe of the list */
static void ohci_update_head(struct ohci *ohci, uint8_t type)
{
	const struct ohci_pipe *first = ohci->control;

	if (type == USB_ENDPOINT_XFER_INT) {
		ohci_update_slots(ohci);
		return;
	}
	if (type == USB_ENDPOINT_XFER_BULK)
		first = ohci->bulk;
	dsb();
	ohci_write(ohci, first ? ohci_dma_address(&first->ed) : 0,
		   type == USB_ENDPOINT_XFER_BULK ? OHCI_REG_BULK_HEAD
						  : OHCI_REG_CONTROL_HEAD);
}

static void ohci_pipe_link(struct ohci_pipe *pipe)
{
	struct ohci_pipe **link = ohci_pipe_list(pipe);
	struct ohci_ed *before = nullptr;

	while (*link && (*link)->period > pipe->period) {
		before = &(*link)->ed;
		link = &(*link)->next;
	}
	pipe->next = *link;
	pipe->ed.next = pipe->next ? ohci_dma_address(&pipe->next->ed) : 0;
	dsb();
	*link = pipe;
	if (before)
		write32(ohci_dma_address(&pipe->ed), &before->next);
	ohci_update_head(pipe->ohci, pipe->type);
}

/* Let the controller look for work on a list again, section 7.1.3 */
static void ohci_list_filled(const struct ohci *ohci, uint8_t type)
{
	if (type == USB_ENDPOINT_XFER_CONTROL) {
		ohci_write(ohci, OHCI_COMMAND_CONTROL_FILLED,
			   OHCI_REG_COMMAND_STATUS);
	} else if (type == USB_ENDPOINT_XFER_BULK) {
		ohci_write(ohci, OHCI_COMMAND_BULK_FILLED,
			   OHCI_REG_COMMAND_STATUS);
	}
}

static uint32_t ohci_list_enable(uint8_t type)
{
	switch (type) {
	case USB_ENDPOINT_XFER_CONTROL:
		return OHCI_CONTROL_CONTROL;
	case USB_ENDPOINT_XFER_BULK:
		return OHCI_CONTROL_BULK;
	default:
		return OHCI_CONTROL_PERIODIC;
	}
}

/* Take a pipe off its list, with the list off meanwhile */
static int ohci_pipe_unlink(struct ohci_pipe *pipe)
{
	struct ohci *ohci = pipe->ohci;
	const uint32_t enable = ohci_list_enable(pipe->type);
	struct ohci_pipe **link = ohci_pipe_list(pipe);
	struct ohci_ed *before = nullptr;
	int ret;

	while (*link && *link != pipe) {
		before = &(*link)->ed;
		link = &(*link)->next;
	}
	if (!*link)
		return USB_ERROR_ARGUMENT;

	ohci_write(ohci, ohci_read(ohci, OHCI_REG_CONTROL) & ~enable,
		   OHCI_REG_CONTROL);
	ret = ohci_wait_frame(ohci);

	*link = pipe->next;
	if (before)
		write32(pipe->ed.next, &before->next);
	ohci_update_head(ohci, pipe->type);
	if (ret < 0)
		return ret;

	/* Start over from the head, it may have stopped at this one */
	if (pipe->type == USB_ENDPOINT_XFER_CONTROL)
		ohci_write(ohci, 0, OHCI_REG_CONTROL_CURRENT);
	else if (pipe->type == USB_ENDPOINT_XFER_BULK)
		ohci_write(ohci, 0, OHCI_REG_BULK_CURRENT);
	ohci_write(ohci, ohci_read(ohci, OHCI_REG_CONTROL) | enable,
		   OHCI_REG_CONTROL);
	ohci_list_filled(ohci, pipe->type);

	return 0;
}

/* The descriptor that ends the list, its contents are never used */
static uint32_t ohci_pipe_end(const struct ohci_pipe *pipe)
{
	return ohci_dma_address(&pipe->td[OHCI_PIPE_TDS - 1]);
}

/* The largest power of two in interval, in frames */
static uint8_t ohci_period(uint8_t interval)
{
	uint8_t period = 1;

	while (period < OHCI_INTERRUPT_SLOTS && period * 2 <= interval)
		period *= 2;

	return period;
}

int ohci_pipe_open(struct ohci *ohci, struct ohci_pipe *pipe, uint8_t address,
		   bool low_speed, uint8_t endpoint, uint8_t attributes,
		   uint16_t max_packet, uint8_t interval)
{
	const uint8_t type = attributes & USB_ENDPOINT_XFER_MASK;

	if (address > OHCI_MAX_ADDRESS || type == USB_ENDPOINT_XFER_ISOC)
		return USB_ERROR_ARGUMENT;
	/* Low speed has no bulk endpoints, USB 2.0 section 5.8 */
	if (low_speed && type == USB_ENDPOINT_XFER_BULK)
		return USB_ERROR_ARGUMENT;
	if (max_packet == 0 ||
	    max_packet > (low_speed ? OHCI_MAX_LS_PACKET : OHCI_MAX_PACKET)) {
		return USB_ERROR_ARGUMENT;
	}

	memset(pipe, 0, sizeof(*pipe));
	pipe->ohci = ohci;
	pipe->type = type;
	pipe->in = endpoint & USB_DIR_IN;
	pipe->period =
		type == USB_ENDPOINT_XFER_INT ? ohci_period(interval) : 1;

	pipe->ed.flags = OHCI_ED_ADDRESS(address) |
			 OHCI_ED_ENDPOINT(endpoint & USB_ENDPOINT_NUMBER_MASK) |
			 OHCI_ED_MAX_PACKET(max_packet);
	if (low_speed)
		pipe->ed.flags |= OHCI_ED_LOW_SPEED;
	/* The descriptors of a control transfer have their own direction */
	if (type != USB_ENDPOINT_XFER_CONTROL)
		pipe->ed.flags |= pipe->in ? OHCI_ED_IN : OHCI_ED_OUT;
	pipe->ed.tail = ohci_pipe_end(pipe);
	pipe->ed.head = pipe->ed.tail;
	ohci_pipe_link(pipe);

	return 0;
}

int ohci_pipe_close(struct ohci_pipe *pipe)
{
	pipe->busy = false;
	return ohci_pipe_unlink(pipe);
}

/* Fill in one descriptor, the last one so far. An IN one writes to buf. */
static void ohci_pipe_add_td(struct ohci_pipe *pipe, uint32_t flags,
			     /* cppcheck-suppress constParameterPointer */
			     void *buf, uint32_t size)
{
	struct ohci_td *td = &pipe->td[pipe->tds];
	const uint32_t address = ohci_dma_address(buf);

	td->flags = flags | OHCI_TD_NOT_ACCESSED | OHCI_TD_NO_INTERRUPT;
	td->buffer = size > 0 ? address : 0;
	td->buffer_end = size > 0 ? address + size - 1 : 0;
	td->next = ohci_pipe_end(pipe);

	if (pipe->tds > 0)
		td[-1].next = ohci_dma_address(td);
	pipe->tds++;
}

/*
 * Hand the descriptors to the controller. It does not write to the endpoint
 * while the list is empty or halted, so one write of the head starts it.
 */
static void ohci_pipe_run(struct ohci_pipe *pipe, uint32_t carry)
{
	pipe->busy = true;
	pipe->result = USB_ERROR_BUSY;
	dsb();
	write32(ohci_dma_address(&pipe->td[0]) | carry, &pipe->ed.head);
	dsb();
	ohci_list_filled(pipe->ohci, pipe->type);
}

int ohci_control_start(struct ohci_pipe *pipe, const struct usb_setup *setup,
		       void *buf)
{
	const bool in = setup->request_type & USB_DIR_IN;
	const uint32_t size = setup->length;

	if (pipe->type != USB_ENDPOINT_XFER_CONTROL ||
	    size > OHCI_MAX_TRANSFER || (size > 0 && !buf)) {
		return USB_ERROR_ARGUMENT;
	}
	if (pipe->busy)
		return USB_ERROR_BUSY;

	pipe->setup = *setup;
	pipe->tds = 0;
	pipe->size = size;
	pipe->data_td = -1;
	ohci_pipe_add_td(pipe, OHCI_TD_SETUP | OHCI_TD_DATA0, &pipe->setup,
			 sizeof(pipe->setup));
	if (size > 0) {
		pipe->data_td = pipe->tds;
		ohci_pipe_add_td(
			pipe,
			(in ? OHCI_TD_IN | OHCI_TD_SHORT_OK : OHCI_TD_OUT) |
				OHCI_TD_DATA1,
			buf, size);
	}
	/* The status stage goes the other way */
	ohci_pipe_add_td(pipe,
			 (in && size > 0 ? OHCI_TD_OUT : OHCI_TD_IN) |
				 OHCI_TD_DATA1,
			 nullptr, 0);
	/* This ends the halt of a failed transfer too */
	ohci_pipe_run(pipe, 0);

	return 0;
}

int ohci_data_start(struct ohci_pipe *pipe, void *buf, uint32_t size)
{
	uint32_t head;

	if (pipe->type == USB_ENDPOINT_XFER_CONTROL ||
	    size > OHCI_MAX_TRANSFER || (size > 0 && !buf)) {
		return USB_ERROR_ARGUMENT;
	}
	if (pipe->busy)
		return USB_ERROR_BUSY;
	head = read32(&pipe->ed.head);
	if (head & OHCI_ED_HALTED)
		return USB_ERROR_STALL;

	pipe->tds = 0;
	pipe->size = size;
	pipe->data_td = 0;
	ohci_pipe_add_td(pipe,
			 pipe->in ? OHCI_TD_IN | OHCI_TD_SHORT_OK : OHCI_TD_OUT,
			 buf, size);
	ohci_pipe_run(pipe, head & OHCI_ED_CARRY);

	return 0;
}

static int ohci_code_error(uint32_t code)
{
	switch (code) {
	case OHCI_CODE_STALL:
		return USB_ERROR_STALL;
	case OHCI_CODE_DATA_OVERRUN:
		return USB_ERROR_BABBLE;
	case OHCI_CODE_BUFFER_OVERRUN:
	case OHCI_CODE_BUFFER_UNDERRUN:
		return USB_ERROR_MEMORY;
	default:
		return USB_ERROR_TRANSFER;
	}
}

int ohci_pipe_done(struct ohci_pipe *pipe)
{
	const uint32_t head = read32(&pipe->ed.head);
	const bool halted = head & OHCI_ED_HALTED;
	int result = pipe->size;

	if (!pipe->busy)
		return pipe->result;

	/*
	 * A descriptor can get a code after every packet, so it is the
	 * endpoint that tells when the controller is through with all of them
	 */
	if (!halted && (head & OHCI_ED_HEAD_MASK) != ohci_pipe_end(pipe))
		return USB_ERROR_BUSY;

	for (int i = 0; i < pipe->tds; i++) {
		const struct ohci_td *td = &pipe->td[i];
		const uint32_t code = OHCI_TD_CODE(read32(&td->flags));
		const uint32_t buffer = read32(&td->buffer);

		/* Its write can still be on the way */
		if (code >= OHCI_CODE_PENDING)
			return USB_ERROR_BUSY;
		if (code != OHCI_CODE_OK) {
			result = ohci_code_error(code);
			break;
		}
		if (i == pipe->data_td && buffer != 0)
			result -= td->buffer_end - buffer + 1;
	}

	/* The data in memory is what the descriptors say from here on */
	dmb();
	pipe->busy = false;
	pipe->result = result;

	return result;
}

int ohci_pipe_abort(struct ohci_pipe *pipe)
{
	int ret;

	if (!pipe->busy)
		return 0;

	pipe->busy = false;
	pipe->result = USB_ERROR_TIMEOUT;
	write32(pipe->ed.flags | OHCI_ED_SKIP, &pipe->ed.flags);
	dsb();
	ret = ohci_wait_frame(pipe->ohci);

	/* The next packet keeps its toggle */
	write32(ohci_pipe_end(pipe) | (read32(&pipe->ed.head) & OHCI_ED_CARRY),
		&pipe->ed.head);
	dsb();
	write32(pipe->ed.flags & ~OHCI_ED_SKIP, &pipe->ed.flags);
	dsb();

	return ret;
}

int ohci_pipe_clear_halt(struct ohci_pipe *pipe)
{
	if (pipe->busy)
		return USB_ERROR_BUSY;

	write32(ohci_pipe_end(pipe), &pipe->ed.head);
	dsb();

	return 0;
}

/* Wait for the transfer that belongs to a call that started at start_us */
static int ohci_pipe_wait(struct ohci_pipe *pipe, uint32_t start_us,
			  uint32_t timeout_us)
{
	int ret;

	while ((ret = ohci_pipe_done(pipe)) == USB_ERROR_BUSY) {
		if (timer_get_us() - start_us > timeout_us) {
			ohci_pipe_abort(pipe);
			return USB_ERROR_TIMEOUT;
		}
	}

	return ret;
}

int ohci_control(struct ohci_pipe *pipe, const struct usb_setup *setup,
		 void *buf, uint32_t timeout_us)
{
	const uint32_t start = timer_get_us();
	const int ret = ohci_control_start(pipe, setup, buf);

	if (ret < 0)
		return ret;
	return ohci_pipe_wait(pipe, start, timeout_us);
}

int ohci_data(struct ohci_pipe *pipe, void *buf, uint32_t size,
	      uint32_t timeout_us)
{
	const uint32_t start = timer_get_us();
	uint8_t *bytes = buf;
	uint32_t moved = 0;

	do {
		uint32_t n = size - moved;
		int ret;

		if (n > OHCI_MAX_TRANSFER)
			n = OHCI_MAX_TRANSFER;
		ret = ohci_data_start(pipe, bytes + moved, n);
		if (ret == 0)
			ret = ohci_pipe_wait(pipe, start, timeout_us);
		if (ret < 0)
			return ret;
		moved += ret;
		if ((uint32_t)ret < n)
			break;
	} while (moved < size);

	return moved;
}
