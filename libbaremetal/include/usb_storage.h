/* SPDX-License-Identifier: MIT */
#ifndef USB_STORAGE_H
#define USB_STORAGE_H

#include <stdint.h>
#include "usb_bus.h"
#include "usb_device.h"

/*
 * USB sticks and disks: the Bulk-Only Transport 1.0 of the mass storage class
 * with SCSI commands. Only logical unit 0, with up to 2^32 blocks. The
 * functions return a USB_ERROR_ or one of these.
 */
#define USB_STORAGE_ERROR_NONE	    -16 /* Not such a device */
#define USB_STORAGE_ERROR_FAILED    -17 /* The command failed, see sense */
#define USB_STORAGE_ERROR_NOT_READY -18 /* No medium, or it takes too long */
#define USB_STORAGE_ERROR_PROTOCOL  -19 /* The answer makes no sense */
#define USB_STORAGE_ERROR_CAPACITY  -20 /* Too large for this driver */

/* The wrappers around each command */
#define USB_STORAGE_CBW_SIZE 31
#define USB_STORAGE_CSW_SIZE 13

/* Why the last command failed, from REQUEST SENSE */
struct usb_storage_sense {
	uint8_t key;
	uint8_t code;
	uint8_t qualifier;
};

struct usb_storage {
	struct usb_device *dev;
	struct usb_pipe in;
	struct usb_pipe out;
	uint8_t in_endpoint;
	uint8_t out_endpoint;
	uint8_t interface;
	uint32_t tag;
	struct usb_storage_sense sense;
	uint32_t sectors;     /* Of sector_size bytes */
	uint32_t sector_size; /* 512 on most */
	bool removable;
	char vendor[9];
	char product[17];
	/* What the controller reads and writes besides the caller's data */
	alignas(4) uint8_t cbw[USB_STORAGE_CBW_SIZE + 1];
	/* A whole packet, for a device that sends more than it should */
	alignas(4) uint8_t csw[64];
	alignas(4) uint8_t reply[64];
};

/*
 * Configure the device that usb_device_init() found, and bring its medium up.
 * USB_STORAGE_ERROR_NONE when it has no storage interface, it is then left as
 * it was. This waits up to a few seconds for a slow disk.
 */
[[nodiscard]] int usb_storage_init(struct usb_storage *storage,
				   struct usb_device *dev);
/* Close the endpoints, before usb_device_fini() */
void usb_storage_fini(struct usb_storage *storage);

/*
 * Move count sectors of the medium. The buffer may have any alignment. A write
 * can stay in the cache of the device until usb_storage_flush().
 */
[[nodiscard]] int usb_storage_read(struct usb_storage *storage, uint32_t sector,
				   uint32_t count, void *buf);
[[nodiscard]] int usb_storage_write(struct usb_storage *storage,
				    uint32_t sector, uint32_t count,
				    const void *buf);
[[nodiscard]] int usb_storage_flush(struct usb_storage *storage);

#endif
