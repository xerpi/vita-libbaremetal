/* SPDX-License-Identifier: MIT */
#ifndef UDC_H
#define UDC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sysroot.h"
#include "usb_phy.h"

/*
 * USB 2.0 device controller, driven by polling. udc_init() sets up a bus,
 * then udc_poll() has to be called often: it attaches to the host when VBUS
 * comes, answers the control requests on endpoint 0 and moves the data of
 * the other endpoints.
 *
 * The device controller shares the PHY of its bus with the host controller,
 * see usb_phy.h. Do not run ehci on the same bus meanwhile.
 */

/* Bus 2 is the USB port of the handhelds, see usb_phy.h */
enum udc_bus {
	UDC_BUS_1 = 1,
	UDC_BUS_2 = 2,
};

#define UDC_ERROR_ARGUMENT -1
#define UDC_ERROR_TIMEOUT  -2 /* A controller command did not complete */
#define UDC_ERROR_PHY	   -3 /* The PHY did not come up */
#define UDC_ERROR_BUSY	   -4 /* The endpoint is still moving data */
#define UDC_ERROR_STATE	   -5 /* Not configured, or the endpoint is off */

/* Endpoints 0 to 7, the odd ones are usually IN and the even ones OUT */
#define UDC_MAX_ENDPOINTS   8
#define UDC_EP0_MAX_PACKET  64
/* Room for the replies built on endpoint 0, like the other speed configuration */
#define UDC_EP0_BUFFER_SIZE 256

/* USB 2.0 chapter 9 */
#define USB_DIR_IN 0x80

#define USB_TYPE_MASK	  0x60
#define USB_TYPE_STANDARD 0x00
#define USB_TYPE_CLASS	  0x20
#define USB_TYPE_VENDOR	  0x40

#define USB_RECIP_MASK	    0x1F
#define USB_RECIP_DEVICE    0x00
#define USB_RECIP_INTERFACE 0x01
#define USB_RECIP_ENDPOINT  0x02

#define USB_REQ_GET_STATUS	  0x00
#define USB_REQ_CLEAR_FEATURE	  0x01
#define USB_REQ_SET_FEATURE	  0x03
#define USB_REQ_SET_ADDRESS	  0x05
#define USB_REQ_GET_DESCRIPTOR	  0x06
#define USB_REQ_SET_DESCRIPTOR	  0x07
#define USB_REQ_GET_CONFIGURATION 0x08
#define USB_REQ_SET_CONFIGURATION 0x09
#define USB_REQ_GET_INTERFACE	  0x0A
#define USB_REQ_SET_INTERFACE	  0x0B

#define USB_DT_DEVICE		     0x01
#define USB_DT_CONFIG		     0x02
#define USB_DT_STRING		     0x03
#define USB_DT_INTERFACE	     0x04
#define USB_DT_ENDPOINT		     0x05
#define USB_DT_DEVICE_QUALIFIER	     0x06
#define USB_DT_OTHER_SPEED_CONFIG    0x07
#define USB_DT_INTERFACE_ASSOCIATION 0x0B

#define USB_DT_DEVICE_SIZE    18
#define USB_DT_CONFIG_SIZE    9
#define USB_DT_INTERFACE_SIZE 9
#define USB_DT_ENDPOINT_SIZE  7
#define USB_DT_QUALIFIER_SIZE 10

#define USB_CONFIG_ATT_ONE	 0x80
#define USB_CONFIG_ATT_SELFPOWER 0x40
#define USB_CONFIG_ATT_WAKEUP	 0x20

#define USB_ENDPOINT_NUMBER_MASK  0x0F
#define USB_ENDPOINT_XFER_CONTROL 0
#define USB_ENDPOINT_XFER_ISOC	  1
#define USB_ENDPOINT_XFER_BULK	  2
#define USB_ENDPOINT_XFER_INT	  3

#define USB_FEATURE_ENDPOINT_HALT	 0
#define USB_FEATURE_DEVICE_REMOTE_WAKEUP 1
#define USB_FEATURE_TEST_MODE		 2

/* TEST_MODE selectors, in the upper byte of the index */
#define USB_TEST_J	      1
#define USB_TEST_K	      2
#define USB_TEST_SE0_NAK      3
#define USB_TEST_PACKET	      4
#define USB_TEST_FORCE_ENABLE 5

/* The language of the string descriptors, English (United States) */
#define USB_LANGID_EN_US 0x0409

/* GET_STATUS replies */
#define USB_STATUS_SELF_POWERED	 0x0001
#define USB_STATUS_REMOTE_WAKEUP 0x0002
#define USB_STATUS_HALTED	 0x0001

/* Standard descriptors, little endian like the CPU */
struct [[gnu::packed]] usb_device_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint16_t bcd_usb;
	uint8_t device_class;
	uint8_t device_subclass;
	uint8_t device_protocol;
	uint8_t max_packet_size0;
	uint16_t vendor_id;
	uint16_t product_id;
	uint16_t bcd_device;
	uint8_t manufacturer_string;
	uint8_t product_string;
	uint8_t serial_string;
	uint8_t num_configurations;
};
static_assert(sizeof(struct usb_device_descriptor) == USB_DT_DEVICE_SIZE);

struct [[gnu::packed]] usb_qualifier_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint16_t bcd_usb;
	uint8_t device_class;
	uint8_t device_subclass;
	uint8_t device_protocol;
	uint8_t max_packet_size0;
	uint8_t num_configurations;
	uint8_t reserved;
};
static_assert(sizeof(struct usb_qualifier_descriptor) == USB_DT_QUALIFIER_SIZE);

/* The head of a configuration, its interfaces and endpoints follow */
struct [[gnu::packed]] usb_config_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint16_t total_length;
	uint8_t num_interfaces;
	uint8_t configuration_value;
	uint8_t configuration_string;
	uint8_t attributes;
	uint8_t max_power; /* In 2 mA units */
};
static_assert(sizeof(struct usb_config_descriptor) == USB_DT_CONFIG_SIZE);

struct [[gnu::packed]] usb_interface_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint8_t interface_number;
	uint8_t alternate_setting;
	uint8_t num_endpoints;
	uint8_t interface_class;
	uint8_t interface_subclass;
	uint8_t interface_protocol;
	uint8_t interface_string;
};
static_assert(sizeof(struct usb_interface_descriptor) == USB_DT_INTERFACE_SIZE);

struct [[gnu::packed]] usb_endpoint_descriptor {
	uint8_t length;
	uint8_t descriptor_type;
	uint8_t endpoint_address;
	uint8_t attributes;
	uint16_t max_packet_size;
	uint8_t interval;
};
static_assert(sizeof(struct usb_endpoint_descriptor) == USB_DT_ENDPOINT_SIZE);

/* The 8 byte SETUP packet of a control transfer */
struct usb_setup {
	uint8_t request_type;
	uint8_t request;
	uint16_t value;
	uint16_t index;
	uint16_t length;
};

enum udc_speed {
	UDC_SPEED_UNKNOWN,
	UDC_SPEED_FULL,
	UDC_SPEED_HIGH,
};

enum udc_state {
	UDC_STATE_DETACHED,   /* No host on the bus */
	UDC_STATE_CHARGER,    /* Power without a host, the bus stays off */
	UDC_STATE_ATTACHED,   /* On the bus, waiting for the bus reset */
	UDC_STATE_DEFAULT,    /* After a bus reset, at address 0 */
	UDC_STATE_ADDRESS,    /* SET_ADDRESS done */
	UDC_STATE_CONFIGURED, /* SET_CONFIGURATION done, endpoints running */
};

/* How an endpoint moves its data */
enum udc_transfer {
	UDC_TRANSFER_DMA,  /* The controller's DMA channel of the endpoint */
	UDC_TRANSFER_FIFO, /* The CPU through the endpoint FIFO */
};

struct udc;

/*
 * The function a gadget implements on top of the controller. udc_poll()
 * answers the standard requests from the descriptors here, and passes the
 * class and vendor requests to setup.
 */
struct udc_driver {
	const struct usb_device_descriptor *device;
	/* Device qualifier, nullptr for full speed only */
	const struct usb_qualifier_descriptor *qualifier;
	/*
	 * The whole configuration at full and at high speed, value 1. Its
	 * interfaces and endpoints follow the head, total_length bytes in all.
	 */
	const struct usb_config_descriptor *config[2];
	/* ASCII strings for string descriptors 1 and up, sent in UTF-16LE */
	const char *const *strings;
	uint8_t string_count;
	/*
	 * A class or vendor request. For a request with an OUT data stage the
	 * data has arrived in buf already. For an IN data stage put the reply
	 * in buf, at most size bytes. Returns the length of the reply, 0 when
	 * there is none, or a negative value to stall the request.
	 */
	int (*setup)(struct udc *udc, const struct usb_setup *setup,
		     uint8_t *buf, size_t size);
	/*
	 * SET_CONFIGURATION with value 1, enable the endpoints here with
	 * udc_ep_enable(), or 0 when the host takes the configuration back
	 */
	void (*set_config)(struct udc *udc, uint8_t value);
	/* Bus reset, suspend or detach: the endpoints are off now */
	void (*reset)(struct udc *udc);
	void *priv;
};

/* The DMA descriptor of an endpoint, the controller reads it from memory */
struct udc_dma_descriptor {
	uint32_t control;
	uint32_t buffer;
	uint32_t size;
	uint32_t next; /* Next descriptor, or UDC_DMA_DESCRIPTOR_LAST */
};

struct udc_ep {
	bool enabled;
	bool in;
	bool halted;
	bool busy; /* A transfer is in flight */
	uint8_t type;
	enum udc_transfer transfer;
	uint16_t max_packet;
	/* IN transfers that fill their last packet end with a zero length one */
	bool zlp;
	/* The transfer in flight */
	uint8_t *buf;
	uint32_t length;
	uint32_t done;
	bool last;  /* FIFO: the last packet is in */
	int result; /* Bytes moved, once it is no longer busy */
};

/* Counters of what udc_poll() has seen, to debug an enumeration */
struct udc_stats {
	uint32_t attaches;
	uint32_t detaches;
	uint32_t bus_resets;
	uint32_t suspends;
	uint32_t resumes;
	uint32_t setups;
	uint32_t stalls;
	uint32_t timeouts; /* Controller commands that did not complete */
	uint32_t phy_errors;
	uint32_t sofs;
	struct usb_setup last_setup;
};

struct udc {
	enum udc_bus bus;
	volatile void *base;
	/* How the multi connector is wired, none when VBUS comes straight in */
	enum sysroot_multi_connector board;
	struct usb_phy phy;
	const struct udc_driver *driver;
	enum udc_state state;
	enum udc_speed speed;
	bool suspended;
	bool remote_wakeup;
	uint8_t address;
	uint8_t config;
	uint8_t test_mode;   /* Selector to start after the status stage */
	uint32_t int_config; /* The mask bits kept in the interrupt register */
	uint32_t attach_us;  /* When the bus came up */
	/*
	 * On the multi connector, take the device off the bus when no host
	 * shows up on the data lines within 500 ms. On by default.
	 */
	bool charger_check;
	bool host_checked; /* That check is done */
	/* The control transfer in progress */
	struct usb_setup setup;
	bool ep0_stalled;
	bool ep0_in;  /* Sending the IN data stage */
	bool ep0_zlp; /* A zero length packet ends the IN data stage */
	bool ep0_out; /* Waiting for the OUT data stage */
	const uint8_t *ep0_data;
	uint32_t ep0_remaining;
	uint32_t ep0_received; /* Bytes of the OUT data stage read so far */
	alignas(4) uint8_t ep0_buf[UDC_EP0_BUFFER_SIZE];
	struct udc_ep ep[UDC_MAX_ENDPOINTS];
	/* Two for each endpoint, the second sends a zero length packet */
	alignas(16) struct udc_dma_descriptor dma[UDC_MAX_ENDPOINTS][2];
	struct udc_stats stats;
};

/*
 * Set the bus up for the gadget driver, after sysroot_init(), syscon_init()
 * and the GPIO clock. The controller starts detached, udc_poll() attaches it
 * when a host shows up. The PSTV has no bus 2.
 */
int udc_init(struct udc *udc, enum udc_bus bus,
	     const struct udc_driver *driver);
/* Take the device off the bus and stop the controller */
void udc_stop(struct udc *udc);
/* Attach, detach, and handle what the host asked for since the last call */
void udc_poll(struct udc *udc);
/* True when the host powers the bus */
bool udc_vbus_present(const struct udc *udc);

/*
 * Turn an endpoint on, from the set_config callback. address has USB_DIR_IN
 * for an IN endpoint.
 */
int udc_ep_enable(struct udc *udc, uint8_t address, uint8_t type,
		  uint16_t max_packet, enum udc_transfer transfer);
void udc_ep_disable(struct udc *udc, uint8_t address);
/*
 * End the IN transfers of an endpoint that fill their last packet with a
 * zero length packet, so that the host sees where they end. Off after
 * udc_ep_enable().
 */
void udc_ep_set_zlp(struct udc *udc, uint8_t address, bool zlp);

/*
 * Start a transfer and return at once. udc_poll() moves the data, then
 * udc_ep_done() gives the bytes moved. An OUT transfer ends with a short
 * packet or when size bytes came in. The buffer has to stay until it ends.
 */
int udc_ep_start(struct udc *udc, uint8_t address, void *buf, uint32_t size);
/* UDC_ERROR_BUSY while the transfer runs, then the bytes moved or an error */
int udc_ep_done(const struct udc *udc, uint8_t address);
/* Stop a transfer, the endpoint takes new ones after this */
void udc_ep_abort(struct udc *udc, uint8_t address);

/* Start a transfer and poll until it ends or timeout_us goes by */
int udc_ep_transfer(struct udc *udc, uint8_t address, void *buf, uint32_t size,
		    uint32_t timeout_us);

#endif
