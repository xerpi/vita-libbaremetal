/* SPDX-License-Identifier: MIT */
#ifndef USB_H
#define USB_H

#include <stdint.h>

/*
 * The requests and descriptors of USB 2.0 chapter 9, for the device side in
 * udc.h and the host side in ehci.h
 */

/* What the host side functions return, in ehci.h, ohci.h and above them */
#define USB_ERROR_ARGUMENT -1
#define USB_ERROR_PHY	   -2 /* The PHY did not come up */
#define USB_ERROR_TIMEOUT  -3 /* The controller or the device took too long */
#define USB_ERROR_BUSY	   -4 /* The transfer is still running */
#define USB_ERROR_STALL	   -5 /* The device refused the transfer */
#define USB_ERROR_TRANSFER -6 /* No valid answer in 3 tries, or it is gone */
#define USB_ERROR_BABBLE   -7 /* The device sent more than it should */
#define USB_ERROR_MEMORY   -8 /* The controller was too slow with memory */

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

/* The packet size of endpoint 0 of every high speed device, section 5.5.3 */
#define USB_MAX_PACKET_SIZE0_HS	       64
/* The smallest one, and that of every low speed device */
#define USB_MIN_PACKET_SIZE0	       8
/* Where max_packet_size0 is in the device descriptor */
#define USB_DT_DEVICE_MAX_PACKET_SIZE0 7

#define USB_CONFIG_ATT_ONE	 0x80
#define USB_CONFIG_ATT_SELFPOWER 0x40
#define USB_CONFIG_ATT_WAKEUP	 0x20

#define USB_ENDPOINT_NUMBER_MASK  0x0F
#define USB_ENDPOINT_XFER_MASK	  0x03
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

#endif
