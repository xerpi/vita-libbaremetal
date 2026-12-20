/* SPDX-License-Identifier: MIT */
#include "udc.h"
#include "gpio.h"
#include "libc.h"
#include "pervasive.h"
#include "syscon.h"
#include "sysroot.h"
#include "timer.h"
#include "utils.h"

#define UDC_BUS1_BASE ((volatile void *)0xE40C0000)
#define UDC_BUS2_BASE ((volatile void *)0xE40D0000)

/* The bridge between the controller and the system bus */
#define UDC_REG_DMA_INTERRUPT	 0x004 /* 1 << n: DMA channel n has events */
#define UDC_REG_INTERRUPT_MASK	 0x010
#define UDC_REG_INTERRUPT_ENABLE 0x014
#define UDC_REG_EVENTS		 0x024 /* Bits 16 to 21 write 1 to clear */
#define UDC_REG_EVENT_ENABLE	 0x028
#define UDC_REG_INIT_CONTROL(n)	 (0x02C + 4 * (n))
#define UDC_REG_POWER_CONTROL	 0x034
#define UDC_REG_STATUS		 0x038

/* The controller */
#define UDC_REG_ADDRESS	     0x200
#define UDC_REG_TEST_MODE    0x208
#define UDC_REG_COMMAND	     0x20C /* Endpoint << 4 | command */
#define UDC_REG_SETUP(n)     (0x210 + 4 * (n))
#define UDC_REG_INT	     0x220
#define UDC_REG_EP_INT_MASK  0x228
#define UDC_REG_EP_SIZE(n)   (0x230 + 0x10 * (n)) /* Max packet size */
#define UDC_REG_EP_STATUS(n) (0x234 + 0x10 * (n))
#define UDC_REG_EP_COUNT(n)  (0x238 + 0x10 * (n)) /* Bytes in the FIFO */
#define UDC_REG_EP_FIFO(n)   (0x23C + 0x10 * (n)) /* 2 bytes a word */

/* The DMA channel of endpoint n, from 1 */
#define UDC_REG_DMA(n)		  (0x500 + 0x100 * ((n) - 1))
#define UDC_REG_DMA_MAX_PACKET(n) (UDC_REG_DMA(n) + 0x00)
#define UDC_REG_DMA_STATUS(n)	  (UDC_REG_DMA(n) + 0x04)
#define UDC_REG_DMA_CONTROL(n)	  (UDC_REG_DMA(n) + 0x08)
#define UDC_REG_DMA_EVENTS(n)	  (UDC_REG_DMA(n) + 0x0C) /* Write 1 to clear */
#define UDC_REG_DMA_CONFIG(n)	  (UDC_REG_DMA(n) + 0x10)
#define UDC_REG_DMA_DESCRIPTOR(n) (UDC_REG_DMA(n) + 0x18)
#define UDC_REG_DMA_RECEIVED(n)	  (UDC_REG_DMA(n) + 0x28)

/* Bridge interrupt routing, the same with polling */
#define UDC_INTERRUPT_MASK_ALL_BUT_0 0xFFFFFFFE
#define UDC_INTERRUPT_ENABLE_ON	     1
#define UDC_EVENT_ENABLE_ALL	     0x380000

/*
 * Events. The low byte has the endpoint 0 events of the interrupt register,
 * cleared through it, the upper bits are bus events.
 */
#define UDC_EVENT_SETUP	     BIT(0)
#define UDC_EVENT_STATUS_NAK BIT(1) /* The host waits for the status stage */
#define UDC_EVENT_STATUS     BIT(2) /* The status stage is over */
#define UDC_EVENT_RX_ZERO    BIT(3)
#define UDC_EVENT_SOF	     BIT(4)
#define UDC_EVENT_EP0	     BIT(5) /* Endpoint 0 sent or received a packet */
#define UDC_EVENT_NAK	     BIT(7)
#define UDC_EVENT_BUS_RESET  BIT(16)
#define UDC_EVENT_SPEED BIT(17) /* The bus reset is over, the speed is known */
#define UDC_EVENT_SUSPEND_RESUME BIT(18)
#define UDC_EVENT_OTHER		 (BIT(19) | BIT(20) | BIT(21))

/* The upper byte of the interrupt register masks events, kept on each write */
#define UDC_INT_CONFIG	 0xD800
#define UDC_INT_MASK_SOF BIT(12)

#define UDC_STATUS_BREAK     (BIT(0) | BIT(1)) /* Bus reset or suspend */
#define UDC_STATUS_SUSPENDED BIT(1)
#define UDC_STATUS_RUNNING   BIT(2)

#define UDC_POWER_SUSPEND 2
#define UDC_POWER_RESUME  4

#define UDC_ADDRESS_MASK       0x7F
#define UDC_ADDRESS_DEFAULT    BIT(8)
#define UDC_ADDRESS_ADDRESSED  BIT(9)
#define UDC_ADDRESS_CONFIGURED BIT(10)
#define UDC_ADDRESS_SPEED_MASK 0x3000
#define UDC_ADDRESS_SPEED_HIGH 0x2000

#define UDC_EP_SIZE_DATA    BIT(12) /* The FIFO holds data */
#define UDC_EP_SIZE_TX_ZERO BIT(15)

#define UDC_EP_STATUS_TYPE(t)	  ((t) << 2)
#define UDC_EP_STATUS_IN	  BIT(7)
#define UDC_EP_STATUS_DISABLED	  BIT(8)
#define UDC_EP_STATUS_STATE_MASK  0xE00
#define UDC_EP_STATUS_STALLED	  0x600
#define UDC_EP_STATUS_INVALID	  0xE00
#define UDC_EP_STATUS_TOGGLE_MASK 0x3000
#define UDC_EP_STATUS_DMA    BIT(14) /* The FIFO belongs to the DMA channel */
#define UDC_EP_STATUS_DOUBLE BIT(15) /* Two packet buffers */

/* Endpoints 1 and 2 have room for two 1024 byte packets, the others 512 */
#define UDC_EP_DOUBLE_MAX_SMALL 0x200
#define UDC_EP_DOUBLE_MAX_LARGE 0x400

#define UDC_CMD_SETUP_FIN      0x1 /* Ends the status stage */
#define UDC_CMD_SET_DATA0      0x2
#define UDC_CMD_EP_RESET       0x3
#define UDC_CMD_EP_STALL       0x4
#define UDC_CMD_EP_INVALID     0x5
#define UDC_CMD_EP_DISABLE     0x7
#define UDC_CMD_EP_ENABLE      0x8
#define UDC_CMD_ALL_EP_INVALID 0x9
#define UDC_CMD_USB_READY      0xA
#define UDC_CMD_SETUP_RECEIVED 0xB
#define UDC_CMD_EP_EOP	       0xC /* Send the short packet in the FIFO */
#define UDC_CMD_EP_FIFO_CLEAR  0xD
#define UDC_CMD_EP_TX_ZERO     0xE
#define UDC_COMMAND(ep, cmd)   ((ep) << 4 | (cmd))
#define UDC_COMMAND_TIMEOUT_US 1000

#define UDC_DMA_CONTROL_START BIT(0)
#define UDC_DMA_CONTROL_ABORT BIT(1)
#define UDC_DMA_STATUS_BUSY   BIT(0)
#define UDC_DMA_CONFIG_ON     BIT(16)

#define UDC_DMA_EVENT_DONE   BIT(0)
#define UDC_DMA_EVENT_SHORT  BIT(2)
#define UDC_DMA_EVENT_END    BIT(3)
#define UDC_DMA_EVENT_CANCEL BIT(4)
#define UDC_DMA_EVENT_ERROR  BIT(6)
#define UDC_DMA_EVENT_FAULT  BIT(8)
#define UDC_DMA_EVENT_RESET  BIT(18)
#define UDC_DMA_EVENTS_OUT_END                                          \
	(UDC_DMA_EVENT_DONE | UDC_DMA_EVENT_SHORT | UDC_DMA_EVENT_END | \
	 UDC_DMA_EVENT_CANCEL)
#define UDC_DMA_EVENTS_ERROR \
	(UDC_DMA_EVENT_ERROR | UDC_DMA_EVENT_FAULT | UDC_DMA_EVENT_RESET)

#define UDC_DMA_DESC_SHORT_END	BIT(0) /* A short packet ends an OUT transfer */
#define UDC_DMA_DESC_END	(BIT(2) | BIT(3)) /* The last descriptor */
#define UDC_DMA_DESC_ISO	BIT(4)
#define UDC_DMA_DESC_IN		BIT(5)
#define UDC_DMA_DESCRIPTOR_LAST 0xFFFFFFFF

/* Reset and clock bits of a bus: the controller, and the part kept parked */
#define UDC_PERVASIVE_DEVICE	0xA
#define UDC_PERVASIVE_PARKED	BIT(3)
#define UDC_PERVASIVE_ALL	0xB
#define UDC_PERVASIVE_MODE	1
#define UDC_PORT_CONTROL_ON	0
#define UDC_PORT_CONTROL_PARKED 2

#define UDC_PHY_TIMEOUT_MS 10
#define UDC_DETACH_MS	   10

/*
 * The multi connector of boards 1 and 2. The power pin is low with power on
 * the connector, the host pin is high once a host drives the data lines.
 */
#define UDC_GPIO_POWER	   5
#define UDC_GPIO_HOST	   12
#define UDC_GPIO_BUS_RESET 24 /* Board 1, high until the speed is known */
#define UDC_GPIO1_DATA	   3  /* The data lines go to the controller */
#define UDC_HOST_CHECK_MS  500

/* Which multi connector wiring a board has, from the hardware info */
#define UDC_HW_BOARD1_MASK_A  0xDF0000
#define UDC_HW_BOARD1_VALUE_A 0x400000
#define UDC_HW_BOARD1_MASK_B  0xFF0000
#define UDC_HW_BOARD1_VALUE_B 0x300000
#define UDC_HW_BOARD2_MASK_A  0xFD0000
#define UDC_HW_BOARD2_VALUE_A 0x800000
#define UDC_HW_BOARD2_MASK_B  0xFF0000
#define UDC_HW_BOARD2_VALUE_B 0x900000

/* PHY settings the first kind of board 2 needs in device mode */
#define UDC_BOARD2_PHY_CONFIG0 0x80C47064
#define UDC_BOARD2_PHY_CONFIG1 0x18

static uint32_t udc_read(const struct udc *udc, uint32_t reg)
{
	return read32(udc->base + reg);
}

static void udc_write(const struct udc *udc, uint32_t val, uint32_t reg)
{
	write32(val, udc->base + reg);
}

static int udc_board(enum udc_bus bus)
{
	const uint32_t hw = syscon_get_hardware_info();

	if (bus != UDC_BUS_2)
		return 0;
	if ((hw & UDC_HW_BOARD1_MASK_A) == UDC_HW_BOARD1_VALUE_A ||
	    (hw & UDC_HW_BOARD1_MASK_B) == UDC_HW_BOARD1_VALUE_B) {
		return 1;
	}
	if ((hw & UDC_HW_BOARD2_MASK_A) == UDC_HW_BOARD2_VALUE_A ||
	    (hw & UDC_HW_BOARD2_MASK_B) == UDC_HW_BOARD2_VALUE_B) {
		return 2;
	}
	return 0;
}

static bool udc_command_done(const struct udc *udc, uint32_t ep, uint32_t cmd)
{
	const uint32_t status = udc_read(udc, UDC_REG_EP_STATUS(ep));

	switch (cmd) {
	case UDC_CMD_SET_DATA0:
		return !(status & UDC_EP_STATUS_TOGGLE_MASK);
	case UDC_CMD_EP_RESET:
		return !(status &
			 (UDC_EP_STATUS_STATE_MASK | UDC_EP_STATUS_DISABLED));
	case UDC_CMD_EP_STALL:
		return (status & UDC_EP_STATUS_STATE_MASK) ==
		       UDC_EP_STATUS_STALLED;
	case UDC_CMD_EP_INVALID:
		return (status & UDC_EP_STATUS_STATE_MASK) ==
		       UDC_EP_STATUS_INVALID;
	case UDC_CMD_EP_DISABLE:
		return status & UDC_EP_STATUS_DISABLED;
	case UDC_CMD_EP_ENABLE:
		return !(status & UDC_EP_STATUS_DISABLED);
	case UDC_CMD_EP_FIFO_CLEAR:
		return udc_read(udc, UDC_REG_EP_COUNT(ep)) == 0 &&
		       !(udc_read(udc, UDC_REG_EP_SIZE(ep)) & UDC_EP_SIZE_DATA);
	case UDC_CMD_EP_TX_ZERO:
		return udc_read(udc, UDC_REG_EP_SIZE(ep)) & UDC_EP_SIZE_TX_ZERO;
	default:
		/* The others take effect at once */
		return true;
	}
}

/* Run a command on an endpoint and wait until it took effect */
static int udc_command(struct udc *udc, uint32_t ep, uint32_t cmd)
{
	udc_write(udc, UDC_COMMAND(ep, cmd), UDC_REG_COMMAND);
	if (!POLL_UNTIL_US(udc_command_done(udc, ep, cmd),
			   UDC_COMMAND_TIMEOUT_US)) {
		udc->stats.timeouts++;
		return UDC_ERROR_TIMEOUT;
	}

	return 0;
}

static void udc_clear_int(const struct udc *udc, uint32_t event)
{
	udc_write(udc, udc->int_config | event, UDC_REG_INT);
}

static bool udc_bus_break(const struct udc *udc)
{
	return udc_read(udc, UDC_REG_STATUS) & UDC_STATUS_BREAK;
}

/* Hold the controller in reset with its clock off, off the bus */
static void udc_park(const struct udc *udc)
{
	pervasive_usb_reset_enable(udc->bus, UDC_PERVASIVE_ALL);
	pervasive_usb_clock_disable(udc->bus, UDC_PERVASIVE_ALL);
	pervasive_usb_set_mode(udc->bus, UDC_PERVASIVE_MODE);
	pervasive_usb_reset_disable(udc->bus, UDC_PERVASIVE_PARKED);
	pervasive_usb_set_port_control(udc->bus, UDC_PORT_CONTROL_PARKED);
}

static bool udc_power_pin(void)
{
	return gpio_port_read(GPIO_BUS_0, UDC_GPIO_POWER) == 0;
}

bool udc_vbus_present(const struct udc *udc)
{
	if (udc->board != 0 && !udc_power_pin())
		return false;

	return pervasive_usb_vbus(udc->bus);
}

static void udc_ep_reset_state(struct udc_ep *ep)
{
	ep->busy = false;
	ep->buf = nullptr;
	ep->length = 0;
	ep->done = 0;
	ep->last = false;
}

/* Forget the endpoints, stopping the transfers still running */
static void udc_reset_endpoints(struct udc *udc)
{
	for (int n = 1; n < UDC_MAX_ENDPOINTS; n++) {
		struct udc_ep *ep = &udc->ep[n];
		if (ep->busy)
			udc_ep_abort(udc, n | (ep->in ? USB_DIR_IN : 0));
		else
			udc_ep_reset_state(ep);
		ep->enabled = false;
		ep->halted = false;
	}
}

static void udc_reset_ep0(struct udc *udc)
{
	udc->ep0_stalled = false;
	udc->ep0_in = false;
	udc->ep0_zlp = false;
	udc->ep0_out = false;
	udc->ep0_data = nullptr;
	udc->ep0_remaining = 0;
	udc->ep0_received = 0;
}

/* The gadget loses its configuration */
static void udc_unconfigure(struct udc *udc)
{
	const bool configured = udc->state == UDC_STATE_CONFIGURED;

	udc_reset_endpoints(udc);
	udc->config = 0;
	if (configured && udc->driver->reset)
		udc->driver->reset(udc);
}

static void udc_detach(struct udc *udc, enum udc_state state)
{
	udc_unconfigure(udc);
	udc_reset_ep0(udc);
	if (udc->board == 1)
		gpio_port_clear(GPIO_BUS_0, UDC_GPIO_BUS_RESET);
	if (udc->board != 0)
		gpio_port_clear(GPIO_BUS_1, UDC_GPIO1_DATA);
	udc_park(udc);
	udc->state = state;
	udc->speed = UDC_SPEED_UNKNOWN;
	udc->suspended = false;
	udc->address = 0;
	udc->stats.detaches++;
}

/* Clock the controller, bring the PHY up and go on the bus */
static int udc_attach(struct udc *udc)
{
	pervasive_usb_reset_enable(udc->bus, UDC_PERVASIVE_PARKED);
	pervasive_usb_set_port_control(udc->bus, UDC_PORT_CONTROL_ON);
	pervasive_usb_clock_enable(udc->bus, UDC_PERVASIVE_DEVICE);
	pervasive_usb_reset_disable(udc->bus, UDC_PERVASIVE_DEVICE);

	udc_write(udc, 0, UDC_REG_INIT_CONTROL(0));
	udc_write(udc, 0, UDC_REG_INIT_CONTROL(1));
	if (!POLL_UNTIL_MS(pervasive_usb_phy_ready(udc->bus),
			   UDC_PHY_TIMEOUT_MS)) {
		udc->stats.phy_errors++;
		udc_park(udc);
		return UDC_ERROR_PHY;
	}

	udc_write(udc, UDC_INTERRUPT_MASK_ALL_BUT_0, UDC_REG_INTERRUPT_MASK);
	udc_write(udc, UDC_INTERRUPT_ENABLE_ON, UDC_REG_INTERRUPT_ENABLE);
	udc_write(udc, UDC_EVENT_ENABLE_ALL, UDC_REG_EVENT_ENABLE);
	if (udc->board != 0)
		gpio_port_set(GPIO_BUS_1, UDC_GPIO1_DATA);
	udc->int_config = UDC_INT_CONFIG;
	udc_clear_int(udc, UDC_EVENT_SOF);

	udc_reset_ep0(udc);
	udc_reset_endpoints(udc);
	udc->state = UDC_STATE_ATTACHED;
	udc->speed = UDC_SPEED_UNKNOWN;
	udc->suspended = false;
	udc->address = 0;
	udc->config = 0;

	udc_write(udc, UDC_EP0_MAX_PACKET, UDC_REG_EP_SIZE(0));
	udc_command(udc, 0, UDC_CMD_USB_READY);
	udc->attach_us = timer_get_us();
	udc->host_checked = false;
	if (udc->board == 1)
		gpio_port_set(GPIO_BUS_0, UDC_GPIO_BUS_RESET);
	udc->stats.attaches++;

	return 0;
}

int udc_init(struct udc *udc, enum udc_bus bus, const struct udc_driver *driver)
{
	if ((bus != UDC_BUS_1 && bus != UDC_BUS_2) || !driver ||
	    !driver->device || !driver->config[0]) {
		return UDC_ERROR_ARGUMENT;
	}
	/* Bus 2 drives the multi connector, the PSTV has none */
	if (bus == UDC_BUS_2 && sysroot_model_is_dolce())
		return UDC_ERROR_ARGUMENT;

	memset(udc, 0, sizeof(*udc));
	udc->bus = bus;
	udc->base = bus == UDC_BUS_1 ? UDC_BUS1_BASE : UDC_BUS2_BASE;
	udc->board = udc_board(bus);
	udc->driver = driver;
	udc->charger_check = true;
	udc->int_config = UDC_INT_CONFIG;

	if (udc->board != 0) {
		gpio_set_port_mode(GPIO_BUS_0, UDC_GPIO_POWER,
				   GPIO_PORT_MODE_INPUT);
		gpio_set_port_mode(GPIO_BUS_0, UDC_GPIO_HOST,
				   GPIO_PORT_MODE_INPUT);
		if (udc->board == 1) {
			gpio_set_port_mode(GPIO_BUS_0, UDC_GPIO_BUS_RESET,
					   GPIO_PORT_MODE_OUTPUT);
			gpio_port_clear(GPIO_BUS_0, UDC_GPIO_BUS_RESET);
		}
		gpio_set_port_mode(GPIO_BUS_1, UDC_GPIO1_DATA,
				   GPIO_PORT_MODE_OUTPUT);
		gpio_port_clear(GPIO_BUS_1, UDC_GPIO1_DATA);
	}
	if (bus == UDC_BUS_2 &&
	    (syscon_get_hardware_info() & UDC_HW_BOARD2_MASK_A) ==
		    UDC_HW_BOARD2_VALUE_A) {
		pervasive_usb_set_phy_config(bus, UDC_BOARD2_PHY_CONFIG0,
					     UDC_BOARD2_PHY_CONFIG1);
	}

	/* Off the bus first, so that the host sees whatever ran before go */
	udc_park(udc);
	mdelay(UDC_DETACH_MS);
	udc->state = UDC_STATE_DETACHED;

	return 0;
}

void udc_stop(struct udc *udc)
{
	udc_detach(udc, UDC_STATE_DETACHED);
}

/* Endpoint 0 */

/* Put the next packet of the IN data stage in the FIFO */
static void udc_ep0_send_packet(struct udc *udc)
{
	const uint32_t n = udc->ep0_remaining < UDC_EP0_MAX_PACKET
				   ? udc->ep0_remaining
				   : UDC_EP0_MAX_PACKET;
	const uint8_t *data = udc->ep0_data;
	uint32_t i;

	for (i = 0; i + 1 < n; i += 2)
		udc_write(udc, data[i] | data[i + 1] << 8, UDC_REG_EP_FIFO(0));
	if (i < n)
		write8(data[i], udc->base + UDC_REG_EP_FIFO(0));

	udc->ep0_data += n;
	udc->ep0_remaining -= n;
	if (n < UDC_EP0_MAX_PACKET) {
		udc_command(udc, 0, UDC_CMD_EP_EOP);
		udc->ep0_zlp = false;
	}
}

/* Wait until the host took the last packet, false when the bus left */
static bool udc_ep0_wait_empty(const struct udc *udc)
{
	return POLL_UNTIL_US(udc_read(udc, UDC_REG_EP_COUNT(0)) == 0 ||
				     udc_bus_break(udc),
			     UDC_COMMAND_TIMEOUT_US) &&
	       !udc_bus_break(udc);
}

static void udc_ep0_stall(struct udc *udc)
{
	udc_command(udc, 0, UDC_CMD_EP_STALL);
	udc->ep0_stalled = true;
	udc->ep0_in = false;
	udc->ep0_out = false;
	udc->stats.stalls++;
}

/* Standard requests without data have their status stage ended at once */
static bool udc_setup_fin_early(const struct usb_setup *setup)
{
	if ((setup->request_type & USB_TYPE_MASK) != USB_TYPE_STANDARD)
		return false;

	switch (setup->request) {
	case USB_REQ_CLEAR_FEATURE:
	case USB_REQ_SET_FEATURE:
	case USB_REQ_SET_ADDRESS:
	case USB_REQ_SET_CONFIGURATION:
	case USB_REQ_SET_INTERFACE:
		return true;
	default:
		return false;
	}
}

static const struct usb_config_descriptor *udc_config_descriptor(
	const struct udc *udc, bool other)
{
	const bool high = (udc->speed == UDC_SPEED_HIGH) != other;

	if (high && udc->driver->config[1])
		return udc->driver->config[1];
	return udc->driver->config[0];
}

static int udc_get_string(struct udc *udc, uint8_t index)
{
	const char *s;
	size_t len;

	if (index == 0) {
		/* English (United States) only */
		udc->ep0_buf[0] = 4;
		udc->ep0_buf[1] = USB_DT_STRING;
		udc->ep0_buf[2] = 0x09;
		udc->ep0_buf[3] = 0x04;
		return 4;
	}
	if (index > udc->driver->string_count)
		return -1;

	s = udc->driver->strings[index - 1];
	len = strlen(s);
	if (2 + 2 * len > 0xFF || 2 + 2 * len > sizeof(udc->ep0_buf))
		return -1;

	udc->ep0_buf[0] = 2 + 2 * len;
	udc->ep0_buf[1] = USB_DT_STRING;
	for (size_t i = 0; i < len; i++) {
		udc->ep0_buf[2 + 2 * i] = s[i];
		udc->ep0_buf[3 + 2 * i] = 0;
	}
	return 2 + 2 * len;
}

static int udc_get_descriptor(struct udc *udc)
{
	const uint8_t type = udc->setup.value >> 8;
	const uint8_t index = udc->setup.value & 0xFF;
	const struct usb_config_descriptor *config;
	uint32_t len;

	switch (type) {
	case USB_DT_DEVICE:
		udc->ep0_data = (const uint8_t *)udc->driver->device;
		return USB_DT_DEVICE_SIZE;
	case USB_DT_CONFIG:
		if (index != 0)
			return -1;
		config = udc_config_descriptor(udc, false);
		udc->ep0_data = (const uint8_t *)config;
		return config->total_length;
	case USB_DT_DEVICE_QUALIFIER:
		if (!udc->driver->qualifier)
			return -1;
		udc->ep0_data = (const uint8_t *)udc->driver->qualifier;
		return USB_DT_QUALIFIER_SIZE;
	case USB_DT_OTHER_SPEED_CONFIG:
		if (index != 0 || !udc->driver->qualifier)
			return -1;
		config = udc_config_descriptor(udc, true);
		len = config->total_length;
		if (len > sizeof(udc->ep0_buf))
			return -1;
		memcpy(udc->ep0_buf, config, len);
		udc->ep0_buf[1] = USB_DT_OTHER_SPEED_CONFIG;
		return len;
	case USB_DT_STRING:
		return udc_get_string(udc, index);
	default:
		return -1;
	}
}

static struct udc_ep *udc_find_ep(struct udc *udc, uint16_t index)
{
	const uint32_t n = index & USB_ENDPOINT_NUMBER_MASK;
	struct udc_ep *ep;

	if (n == 0 || n >= UDC_MAX_ENDPOINTS)
		return nullptr;
	ep = &udc->ep[n];
	if (!ep->enabled || ep->in != !!(index & USB_DIR_IN))
		return nullptr;
	return ep;
}

static void udc_ep_halt(struct udc *udc, uint8_t address, bool halt)
{
	const uint32_t n = address & USB_ENDPOINT_NUMBER_MASK;

	udc_ep_abort(udc, address);
	if (halt) {
		udc_command(udc, n, UDC_CMD_EP_FIFO_CLEAR);
		udc_command(udc, n, UDC_CMD_EP_STALL);
	} else {
		/* Back to DATA0, as a cleared halt needs */
		udc_command(udc, n, UDC_CMD_EP_RESET);
	}
	udc->ep[n].halted = halt;
}

static int udc_feature(struct udc *udc, bool set)
{
	const struct usb_setup *setup = &udc->setup;
	const uint8_t attributes = udc->driver->config[0]->attributes;

	switch (setup->request_type & USB_RECIP_MASK) {
	case USB_RECIP_DEVICE:
		if (setup->value == USB_FEATURE_DEVICE_REMOTE_WAKEUP &&
		    (attributes & USB_CONFIG_ATT_WAKEUP) &&
		    udc->state >= UDC_STATE_ADDRESS) {
			udc->remote_wakeup = set;
			return 0;
		}
		if (set && setup->value == USB_FEATURE_TEST_MODE &&
		    (setup->index >> 8) >= 1 && (setup->index >> 8) <= 4) {
			udc->test_mode = setup->index >> 8;
			return 0;
		}
		return -1;
	case USB_RECIP_ENDPOINT:
		if (setup->value != USB_FEATURE_ENDPOINT_HALT ||
		    udc->state != UDC_STATE_CONFIGURED) {
			return -1;
		}
		if ((setup->index & USB_ENDPOINT_NUMBER_MASK) == 0)
			return 0;
		if (!udc_find_ep(udc, setup->index))
			return -1;
		udc_ep_halt(udc, setup->index, set);
		return 0;
	default:
		return -1;
	}
}

static int udc_get_status(struct udc *udc)
{
	const struct usb_setup *setup = &udc->setup;
	uint16_t status = 0;

	switch (setup->request_type & USB_RECIP_MASK) {
	case USB_RECIP_DEVICE:
		if (udc->driver->config[0]->attributes &
		    USB_CONFIG_ATT_SELFPOWER) {
			status |= USB_STATUS_SELF_POWERED;
		}
		if (udc->remote_wakeup)
			status |= USB_STATUS_REMOTE_WAKEUP;
		break;
	case USB_RECIP_INTERFACE:
		if (udc->state != UDC_STATE_CONFIGURED)
			return -1;
		break;
	case USB_RECIP_ENDPOINT:
		if ((setup->index & USB_ENDPOINT_NUMBER_MASK) != 0) {
			const struct udc_ep *ep =
				udc_find_ep(udc, setup->index);
			if (!ep)
				return -1;
			if (ep->halted)
				status |= USB_STATUS_HALTED;
		}
		break;
	default:
		return -1;
	}

	udc->ep0_buf[0] = status & 0xFF;
	udc->ep0_buf[1] = status >> 8;
	return 2;
}

static int udc_set_address(struct udc *udc)
{
	const uint16_t address = udc->setup.value;

	if (address > UDC_ADDRESS_MASK || udc->state > UDC_STATE_ADDRESS)
		return -1;

	if (address == 0) {
		udc_write(udc, UDC_ADDRESS_DEFAULT, UDC_REG_ADDRESS);
		udc->state = UDC_STATE_DEFAULT;
	} else {
		udc_write(udc, address | UDC_ADDRESS_ADDRESSED,
			  UDC_REG_ADDRESS);
		udc->state = UDC_STATE_ADDRESS;
	}
	udc->address = address;
	return 0;
}

static int udc_set_configuration(struct udc *udc)
{
	const uint16_t value = udc->setup.value;
	const uint8_t config_value =
		udc->driver->config[0]->configuration_value;

	if (udc->state < UDC_STATE_ADDRESS)
		return -1;

	if (value == 0) {
		if (udc->state == UDC_STATE_CONFIGURED) {
			udc_write(udc, udc->address | UDC_ADDRESS_ADDRESSED,
				  UDC_REG_ADDRESS);
			udc_command(udc, 0, UDC_CMD_ALL_EP_INVALID);
			udc_reset_endpoints(udc);
			udc->config = 0;
			udc->state = UDC_STATE_ADDRESS;
			if (udc->driver->set_config)
				udc->driver->set_config(udc, 0);
		}
		return 0;
	}
	if (value != config_value)
		return -1;

	udc_write(udc, udc->address | UDC_ADDRESS_CONFIGURED, UDC_REG_ADDRESS);
	if (udc->state == UDC_STATE_CONFIGURED)
		udc_unconfigure(udc);
	udc->state = UDC_STATE_CONFIGURED;
	udc->config = value;
	if (udc->driver->set_config)
		udc->driver->set_config(udc, value);
	return 0;
}

/*
 * Alternate setting 0 of an interface, the only one there is. The endpoints
 * of the interface start again from DATA0.
 */
static int udc_set_interface(struct udc *udc)
{
	const struct usb_setup *setup = &udc->setup;
	const struct usb_config_descriptor *head =
		udc_config_descriptor(udc, false);
	const uint8_t *config = (const uint8_t *)head;
	const uint32_t total = head->total_length;
	bool found = false;
	bool inside = false;

	if (udc->state != UDC_STATE_CONFIGURED || setup->value != 0)
		return -1;

	for (uint32_t i = 0; i + 1 < total && config[i] >= 2; i += config[i]) {
		const uint8_t type = config[i + 1];

		if (type == USB_DT_INTERFACE) {
			inside = config[i + 2] == setup->index;
			found |= inside;
		} else if (type == USB_DT_ENDPOINT && inside) {
			if (udc_find_ep(udc, config[i + 2]))
				udc_ep_halt(udc, config[i + 2], false);
		}
	}

	return found ? 0 : -1;
}

/*
 * A standard request. Returns the length of the IN reply in ep0_data, 0 for
 * none, or a negative value to stall.
 */
static int udc_standard_request(struct udc *udc)
{
	const struct usb_setup *setup = &udc->setup;

	udc->ep0_data = udc->ep0_buf;
	switch (setup->request) {
	case USB_REQ_GET_STATUS:
		return udc_get_status(udc);
	case USB_REQ_CLEAR_FEATURE:
		return udc_feature(udc, false);
	case USB_REQ_SET_FEATURE:
		return udc_feature(udc, true);
	case USB_REQ_SET_ADDRESS:
		return udc_set_address(udc);
	case USB_REQ_GET_DESCRIPTOR:
		return udc_get_descriptor(udc);
	case USB_REQ_GET_CONFIGURATION:
		udc->ep0_buf[0] = udc->config;
		return 1;
	case USB_REQ_SET_CONFIGURATION:
		return udc_set_configuration(udc);
	case USB_REQ_GET_INTERFACE:
		if (udc->state != UDC_STATE_CONFIGURED)
			return -1;
		/* No alternate settings */
		udc->ep0_buf[0] = 0;
		return 1;
	case USB_REQ_SET_INTERFACE:
		return udc_set_interface(udc);
	default:
		return -1;
	}
}

static int udc_dispatch(struct udc *udc)
{
	if ((udc->setup.request_type & USB_TYPE_MASK) == USB_TYPE_STANDARD)
		return udc_standard_request(udc);

	udc->ep0_data = udc->ep0_buf;
	if (!udc->driver->setup)
		return -1;
	return udc->driver->setup(udc, &udc->setup, udc->ep0_buf,
				  sizeof(udc->ep0_buf));
}

static void udc_handle_setup(struct udc *udc)
{
	struct usb_setup *setup = &udc->setup;
	uint32_t word;
	int ret;

	udc_clear_int(udc, UDC_EVENT_SETUP);
	udc_reset_ep0(udc);

	word = udc_read(udc, UDC_REG_SETUP(0));
	setup->request_type = word & 0xFF;
	setup->request = (word >> 8) & 0xFF;
	setup->value = udc_read(udc, UDC_REG_SETUP(1));
	setup->index = udc_read(udc, UDC_REG_SETUP(2));
	setup->length = udc_read(udc, UDC_REG_SETUP(3));
	udc_command(udc, 0, UDC_CMD_SETUP_RECEIVED);
	udc->stats.setups++;
	udc->stats.last_setup = *setup;

	/* An OUT data stage: the request runs once its data is in */
	if (!(setup->request_type & USB_DIR_IN) && setup->length > 0) {
		if (setup->length > sizeof(udc->ep0_buf))
			udc_ep0_stall(udc);
		else
			udc->ep0_out = true;
		udc->ep0_received = 0;
		return;
	}

	ret = udc_dispatch(udc);
	if (ret < 0) {
		udc_ep0_stall(udc);
		return;
	}

	if ((setup->request_type & USB_DIR_IN) && setup->length > 0) {
		udc->ep0_remaining =
			(uint32_t)ret < setup->length ? ret : setup->length;
		/* A reply shorter than asked ends with a short packet */
		udc->ep0_zlp = udc->ep0_remaining < setup->length;
		udc->ep0_in = true;
		if (udc_ep0_wait_empty(udc))
			udc_ep0_send_packet(udc);
	} else if (udc_setup_fin_early(setup)) {
		udc_command(udc, 0, UDC_CMD_SETUP_FIN);
	}
}

/*
 * Read the OUT data stage, then run the request. Packets that have not come
 * yet are read on a later EP0 event, from where this one stopped.
 */
static void udc_ep0_receive(struct udc *udc)
{
	const uint32_t length = udc->setup.length;
	uint32_t received = udc->ep0_received;

	while (received < length) {
		if (!POLL_UNTIL_US(udc_read(udc, UDC_REG_EP_COUNT(0)) != 0 ||
					   udc_bus_break(udc),
				   UDC_COMMAND_TIMEOUT_US) ||
		    udc_bus_break(udc)) {
			udc->ep0_received = received;
			return;
		}

		const uint32_t word = udc_read(udc, UDC_REG_EP_FIFO(0));
		udc->ep0_buf[received++] = word & 0xFF;
		if (received < length)
			udc->ep0_buf[received++] = (word >> 8) & 0xFF;
	}
	udc->ep0_received = received;

	udc->ep0_out = false;
	if (udc_dispatch(udc) < 0)
		udc_ep0_stall(udc);
	else
		udc_command(udc, 0, UDC_CMD_SETUP_FIN);
}

static void udc_handle_ep0(struct udc *udc)
{
	udc_clear_int(udc, UDC_EVENT_EP0);

	if (udc_read(udc, UDC_REG_EP_COUNT(0)) == 0) {
		/* The host took an IN packet */
		if (udc->ep0_in && (udc->ep0_remaining > 0 || udc->ep0_zlp)) {
			if (udc_ep0_wait_empty(udc))
				udc_ep0_send_packet(udc);
		} else {
			udc->ep0_in = false;
		}
	} else if (udc->ep0_out) {
		udc_ep0_receive(udc);
	} else {
		udc_ep0_stall(udc);
	}
}

static void udc_handle_status_nak(struct udc *udc)
{
	udc_clear_int(udc, UDC_EVENT_STATUS_NAK);
	/* Not before the OUT data stage is in */
	if (udc_read(udc, UDC_REG_EP_COUNT(0)) == 0 && !udc->ep0_stalled &&
	    !udc->ep0_out && !udc_setup_fin_early(&udc->setup)) {
		udc_command(udc, 0, UDC_CMD_SETUP_FIN);
	}
}

static void udc_handle_status(struct udc *udc)
{
	/* A test mode starts once the request is acknowledged */
	if (udc->test_mode) {
		udc_write(udc, udc->test_mode, UDC_REG_TEST_MODE);
		udc->test_mode = 0;
	}
	udc_clear_int(udc, UDC_EVENT_STATUS);
}

/* Bus events */

static void udc_handle_bus_reset(struct udc *udc)
{
	if (udc->board == 1)
		gpio_port_set(GPIO_BUS_0, UDC_GPIO_BUS_RESET);
	udc_write(udc, UDC_EVENT_BUS_RESET, UDC_REG_EVENTS);

	udc_unconfigure(udc);
	udc_reset_ep0(udc);
	udc->state = UDC_STATE_DEFAULT;
	udc->speed = UDC_SPEED_UNKNOWN;
	udc->suspended = false;
	udc->address = 0;
	udc->remote_wakeup = false;
	udc->stats.bus_resets++;
}

static void udc_handle_speed(struct udc *udc)
{
	udc_write(udc, UDC_EVENT_SPEED, UDC_REG_EVENTS);
	if (udc->board == 1)
		gpio_port_clear(GPIO_BUS_0, UDC_GPIO_BUS_RESET);
	if (udc->speed != UDC_SPEED_UNKNOWN)
		return;

	if ((udc_read(udc, UDC_REG_ADDRESS) & UDC_ADDRESS_SPEED_MASK) ==
	    UDC_ADDRESS_SPEED_HIGH) {
		udc->speed = UDC_SPEED_HIGH;
	} else {
		udc->speed = UDC_SPEED_FULL;
	}
	udc_write(udc, 0xFF, UDC_REG_EP_INT_MASK);
}

static void udc_handle_suspend_resume(struct udc *udc)
{
	udc_write(udc, UDC_EVENT_SUSPEND_RESUME, UDC_REG_EVENTS);

	if (!(udc_read(udc, UDC_REG_STATUS) & UDC_STATUS_SUSPENDED)) {
		udc_write(udc, UDC_POWER_RESUME, UDC_REG_POWER_CONTROL);
		POLL_UNTIL_MS(pervasive_usb_phy_ready(udc->bus),
			      UDC_PHY_TIMEOUT_MS);
		udc->int_config &= ~UDC_INT_MASK_SOF;
		udc_clear_int(udc, UDC_EVENT_SOF);
		if (udc->suspended)
			udc->stats.resumes++;
		udc->suspended = false;
	} else if (!udc->suspended) {
		udc->suspended = true;
		udc->stats.suspends++;
		/*
		 * The transfers in flight are lost. Abort them while the
		 * controller still runs its commands, then suspend the PHY.
		 */
		for (int n = 1; n < UDC_MAX_ENDPOINTS; n++) {
			if (udc->ep[n].busy) {
				udc_ep_abort(
					udc,
					n | (udc->ep[n].in ? USB_DIR_IN : 0));
			}
		}
		udc_write(udc, UDC_POWER_SUSPEND, UDC_REG_POWER_CONTROL);
	}
}

/* Other endpoints */

static void udc_ep_finish(struct udc_ep *ep, int result)
{
	ep->result = result;
	ep->busy = false;
}

static void udc_fifo_write_packet(struct udc *udc, uint32_t n)
{
	struct udc_ep *ep = &udc->ep[n];
	const uint32_t left = ep->length - ep->done;
	const uint32_t size = left < ep->max_packet ? left : ep->max_packet;
	const uint8_t *data = ep->buf + ep->done;
	uint32_t i;

	for (i = 0; i + 1 < size; i += 2)
		udc_write(udc, data[i] | data[i + 1] << 8, UDC_REG_EP_FIFO(n));
	if (i < size)
		write8(data[i], udc->base + UDC_REG_EP_FIFO(n));

	ep->done += size;
	if (size < ep->max_packet) {
		/* Also sends the zero length packet after whole packets */
		udc_command(udc, n, UDC_CMD_EP_EOP);
		ep->last = true;
	} else if (ep->done == ep->length && !ep->zlp) {
		ep->last = true;
	}
}

static void udc_fifo_read_packet(struct udc *udc, uint32_t n, uint32_t count)
{
	struct udc_ep *ep = &udc->ep[n];

	for (uint32_t i = 0; i < count; i += 2) {
		const uint32_t word = udc_read(udc, UDC_REG_EP_FIFO(n));
		if (ep->done < ep->length)
			ep->buf[ep->done++] = word & 0xFF;
		if (i + 1 < count && ep->done < ep->length)
			ep->buf[ep->done++] = (word >> 8) & 0xFF;
	}

	if (count < ep->max_packet || ep->done >= ep->length)
		udc_ep_finish(ep, ep->done);
}

static void udc_fifo_service(struct udc *udc, uint32_t n)
{
	struct udc_ep *ep = &udc->ep[n];
	const uint32_t count = udc_read(udc, UDC_REG_EP_COUNT(n));

	if (!ep->in) {
		if (count != 0)
			udc_fifo_read_packet(udc, n, count);
		return;
	}

	if (count != 0)
		return;
	if (!ep->last) {
		udc_fifo_write_packet(udc, n);
		return;
	}
	/*
	 * The count is that of the buffer the CPU fills, the other one of a
	 * double buffered endpoint can still hold the last packet
	 */
	if (udc_read(udc, UDC_REG_EP_SIZE(n)) & UDC_EP_SIZE_DATA)
		return;
	udc_ep_finish(ep, ep->done);
}

static void udc_dma_service(struct udc *udc, uint32_t n)
{
	struct udc_ep *ep = &udc->ep[n];
	const uint32_t events = udc_read(udc, UDC_REG_DMA_EVENTS(n));

	if (events == 0)
		return;
	udc_write(udc, events, UDC_REG_DMA_EVENTS(n));

	if (events & UDC_DMA_EVENTS_ERROR)
		udc_ep_abort(udc, n | (ep->in ? USB_DIR_IN : 0));
	else if (ep->in && (events & UDC_DMA_EVENT_DONE))
		udc_ep_finish(ep, ep->length);
	else if (!ep->in && (events & UDC_DMA_EVENTS_OUT_END))
		udc_ep_finish(ep, udc_read(udc, UDC_REG_DMA_RECEIVED(n)));
}

static void udc_service_endpoints(struct udc *udc)
{
	for (uint32_t n = 1; n < UDC_MAX_ENDPOINTS; n++) {
		const struct udc_ep *ep = &udc->ep[n];

		if (!ep->busy)
			continue;
		if (ep->transfer == UDC_TRANSFER_DMA)
			udc_dma_service(udc, n);
		else
			udc_fifo_service(udc, n);
	}
}

void udc_poll(struct udc *udc)
{
	uint32_t events;

	switch (udc->state) {
	case UDC_STATE_DETACHED:
		if (udc_vbus_present(udc))
			udc_attach(udc);
		return;
	case UDC_STATE_CHARGER:
		if (!pervasive_usb_vbus(udc->bus))
			udc->state = UDC_STATE_DETACHED;
		return;
	default:
		break;
	}

	if (!pervasive_usb_vbus(udc->bus)) {
		udc_detach(udc, UDC_STATE_DETACHED);
		return;
	}

	/*
	 * VBUS but no host on the data lines, or the power pin already gone:
	 * a charger. It stays one until VBUS goes away.
	 */
	if (udc->board != 0 && udc->charger_check && !udc->host_checked &&
	    timer_get_us() - udc->attach_us >= UDC_HOST_CHECK_MS * 1000) {
		udc->host_checked = true;
		if (!udc_power_pin() ||
		    gpio_port_read(GPIO_BUS_0, UDC_GPIO_HOST) == 0) {
			udc_detach(udc, UDC_STATE_CHARGER);
			return;
		}
	}

	events = udc_read(udc, UDC_REG_EVENTS);
	if (events & UDC_EVENT_NAK)
		udc_clear_int(udc, UDC_EVENT_NAK);
	if (events & UDC_EVENT_EP0)
		udc_handle_ep0(udc);
	if (events & UDC_EVENT_RX_ZERO)
		udc_clear_int(udc, UDC_EVENT_RX_ZERO);
	if (events & UDC_EVENT_SETUP)
		udc_handle_setup(udc);
	if (events & UDC_EVENT_STATUS_NAK)
		udc_handle_status_nak(udc);
	if (events & UDC_EVENT_STATUS)
		udc_handle_status(udc);
	if (events & UDC_EVENT_SOF) {
		/* Only the first start of frame is of interest */
		const uint32_t config = udc->int_config;
		udc->int_config |= UDC_INT_MASK_SOF;
		udc_write(udc, config | UDC_INT_MASK_SOF | UDC_EVENT_SOF,
			  UDC_REG_INT);
		udc->stats.sofs++;
	}
	if (events & UDC_EVENT_BUS_RESET)
		udc_handle_bus_reset(udc);
	if (events & UDC_EVENT_SPEED)
		udc_handle_speed(udc);
	if (events & UDC_EVENT_SUSPEND_RESUME)
		udc_handle_suspend_resume(udc);
	if (events & UDC_EVENT_OTHER)
		udc_write(udc, events & UDC_EVENT_OTHER, UDC_REG_EVENTS);

	udc_service_endpoints(udc);
}

int udc_ep_enable(struct udc *udc, uint8_t address, uint8_t type,
		  uint16_t max_packet, enum udc_transfer transfer)
{
	const uint32_t n = address & USB_ENDPOINT_NUMBER_MASK;
	const bool in = address & USB_DIR_IN;
	const uint32_t double_max =
		n <= 2 ? UDC_EP_DOUBLE_MAX_LARGE : UDC_EP_DOUBLE_MAX_SMALL;
	struct udc_ep *ep;
	uint32_t status;

	if (n == 0 || n >= UDC_MAX_ENDPOINTS ||
	    type == USB_ENDPOINT_XFER_CONTROL || max_packet == 0 ||
	    max_packet > UDC_EP_DOUBLE_MAX_LARGE) {
		return UDC_ERROR_ARGUMENT;
	}

	ep = &udc->ep[n];
	if (ep->busy)
		udc_ep_abort(udc, address);

	status = UDC_EP_STATUS_TYPE(type);
	if (in)
		status |= UDC_EP_STATUS_IN;
	if (transfer == UDC_TRANSFER_DMA)
		status |= UDC_EP_STATUS_DMA;
	if (max_packet <= double_max)
		status |= UDC_EP_STATUS_DOUBLE;

	udc_write(udc, ALIGN(max_packet, 2), UDC_REG_EP_SIZE(n));
	udc_write(udc, status, UDC_REG_EP_STATUS(n));
	if (transfer == UDC_TRANSFER_DMA)
		udc_write(udc, max_packet, UDC_REG_DMA_MAX_PACKET(n));
	udc_command(udc, n, UDC_CMD_EP_DISABLE);
	udc_command(udc, n, UDC_CMD_EP_RESET);
	if (transfer == UDC_TRANSFER_DMA) {
		/* Events a bus reset left on the channel would end the next transfer */
		udc_write(udc, udc_read(udc, UDC_REG_DMA_EVENTS(n)),
			  UDC_REG_DMA_EVENTS(n));
		udc_write(udc, UDC_DMA_CONFIG_ON, UDC_REG_DMA_CONFIG(n));
	}

	udc_ep_reset_state(ep);
	ep->enabled = true;
	ep->in = in;
	ep->halted = false;
	ep->type = type;
	ep->transfer = transfer;
	ep->max_packet = max_packet;
	ep->zlp = false;
	ep->result = 0;

	return 0;
}

void udc_ep_disable(struct udc *udc, uint8_t address)
{
	const uint32_t n = address & USB_ENDPOINT_NUMBER_MASK;

	if (n == 0 || n >= UDC_MAX_ENDPOINTS || !udc->ep[n].enabled)
		return;

	udc_ep_abort(udc, address);
	udc_command(udc, n, UDC_CMD_EP_INVALID);
	udc->ep[n].enabled = false;
}

void udc_ep_set_zlp(struct udc *udc, uint8_t address, bool zlp)
{
	const uint32_t n = address & USB_ENDPOINT_NUMBER_MASK;

	if (n > 0 && n < UDC_MAX_ENDPOINTS)
		udc->ep[n].zlp = zlp;
}

static struct udc_ep *udc_ep_check(struct udc *udc, uint8_t address)
{
	const uint32_t n = address & USB_ENDPOINT_NUMBER_MASK;
	struct udc_ep *ep;

	if (n == 0 || n >= UDC_MAX_ENDPOINTS)
		return nullptr;
	ep = &udc->ep[n];
	if (ep->in != !!(address & USB_DIR_IN))
		return nullptr;
	return ep;
}

static uint32_t udc_dma_descriptor_control(const struct udc_ep *ep)
{
	uint32_t control = UDC_DMA_DESC_END;

	if (ep->in)
		control |= UDC_DMA_DESC_IN;
	else if (ep->type != USB_ENDPOINT_XFER_CONTROL)
		control |= UDC_DMA_DESC_SHORT_END;
	if (ep->type == USB_ENDPOINT_XFER_ISOC)
		control |= UDC_DMA_DESC_ISO;
	return control;
}

int udc_ep_start(struct udc *udc, uint8_t address, void *buf, uint32_t size)
{
	const uint32_t n = address & USB_ENDPOINT_NUMBER_MASK;
	struct udc_ep *ep = udc_ep_check(udc, address);
	struct udc_dma_descriptor *desc;

	if (!ep || (size > 0 && !buf))
		return UDC_ERROR_ARGUMENT;
	if (!ep->enabled || ep->halted || udc->suspended ||
	    udc->state != UDC_STATE_CONFIGURED) {
		return UDC_ERROR_STATE;
	}
	if (ep->busy)
		return UDC_ERROR_BUSY;
	/* An OUT transfer needs room for at least one byte */
	if (!ep->in && size == 0)
		return UDC_ERROR_ARGUMENT;

	udc_ep_reset_state(ep);
	ep->buf = buf;
	ep->length = size;
	ep->result = UDC_ERROR_BUSY;
	ep->busy = true;

	if (ep->transfer == UDC_TRANSFER_FIFO) {
		if (ep->in && udc_read(udc, UDC_REG_EP_COUNT(n)) == 0)
			udc_fifo_write_packet(udc, n);
		return 0;
	}

	desc = udc->dma[n];
	desc[0].control = udc_dma_descriptor_control(ep);
	desc[0].buffer = size > 0 ? (uintptr_t)buf : 0;
	desc[0].size = size;
	desc[0].next = UDC_DMA_DESCRIPTOR_LAST;
	if (ep->in && ep->zlp && size > 0 && size % ep->max_packet == 0) {
		/* The data, then a zero length packet ends the transfer */
		desc[1] = desc[0];
		desc[1].buffer = 0;
		desc[1].size = 0;
		desc[0].control &= ~UDC_DMA_DESC_END;
		desc[0].next = (uintptr_t)&desc[1];
	}
	dsb();
	udc_write(udc, (uintptr_t)desc, UDC_REG_DMA_DESCRIPTOR(n));
	udc_write(udc, UDC_DMA_CONTROL_START, UDC_REG_DMA_CONTROL(n));

	return 0;
}

int udc_ep_done(const struct udc *udc, uint8_t address)
{
	const uint32_t n = address & USB_ENDPOINT_NUMBER_MASK;

	if (n == 0 || n >= UDC_MAX_ENDPOINTS)
		return UDC_ERROR_ARGUMENT;
	if (udc->ep[n].busy)
		return UDC_ERROR_BUSY;
	return udc->ep[n].result;
}

void udc_ep_abort(struct udc *udc, uint8_t address)
{
	const uint32_t n = address & USB_ENDPOINT_NUMBER_MASK;
	struct udc_ep *ep;

	if (n == 0 || n >= UDC_MAX_ENDPOINTS)
		return;
	ep = &udc->ep[n];

	if (ep->transfer == UDC_TRANSFER_DMA) {
		/* Let a running burst end, then abort the channel */
		clrbits32(udc->base + UDC_REG_DMA_CONTROL(n),
			  UDC_DMA_CONTROL_START);
		POLL_UNTIL_US(!(udc_read(udc, UDC_REG_DMA_STATUS(n)) &
				UDC_DMA_STATUS_BUSY),
			      UDC_COMMAND_TIMEOUT_US);
		udc_write(udc, UDC_DMA_CONTROL_ABORT, UDC_REG_DMA_CONTROL(n));
		POLL_UNTIL_US(udc_read(udc, UDC_REG_DMA_CONTROL(n)) ==
					      UDC_DMA_CONTROL_ABORT ||
				      udc_bus_break(udc),
			      UDC_COMMAND_TIMEOUT_US);
		udc_write(udc, 0, UDC_REG_DMA_CONTROL(n));
		udc_write(udc, udc_read(udc, UDC_REG_DMA_EVENTS(n)),
			  UDC_REG_DMA_EVENTS(n));
	}
	if (udc_read(udc, UDC_REG_STATUS) & UDC_STATUS_RUNNING)
		udc_command(udc, n, UDC_CMD_EP_FIFO_CLEAR);

	if (ep->busy)
		ep->result = UDC_ERROR_STATE;
	udc_ep_reset_state(ep);
}

int udc_ep_transfer(struct udc *udc, uint8_t address, void *buf, uint32_t size,
		    uint32_t timeout_us)
{
	const uint32_t start = timer_get_us();
	int ret = udc_ep_start(udc, address, buf, size);

	if (ret < 0)
		return ret;

	while ((ret = udc_ep_done(udc, address)) == UDC_ERROR_BUSY) {
		if (timer_get_us() - start > timeout_us) {
			udc_ep_abort(udc, address);
			return UDC_ERROR_TIMEOUT;
		}
		udc_poll(udc);
	}

	return ret;
}
