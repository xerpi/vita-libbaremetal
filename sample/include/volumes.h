/* SPDX-License-Identifier: MIT */
#ifndef VOLUMES_H
#define VOLUMES_H

#include <stddef.h>
#include <stdint.h>
#include <baremetal/fat.h>
#include <baremetal/part.h>
#include <baremetal/sdif.h>
#include <baremetal/usb_storage.h>

/* What volumes_list() found, for the screen */
struct parts_result {
	int ret;
	enum part_format format;
	uint8_t count;
};

/*
 * Read the partition table of a device and log every entry with the file
 * system it holds, and what FatFs finds on the FAT and exFAT ones. Without a
 * table, do the same for a volume from sector 0. The sample only reads, so
 * its disks have no write function.
 */
struct parts_result volumes_list(const char *name,
				 const struct fat_disk *device);
/* A read only disk over the whole card of an SDIF host */
struct fat_disk volumes_sdif_disk(const struct sdif_device *dev);
/* The same for a USB stick */
struct fat_disk volumes_usb_disk(struct usb_storage *storage);
/* A device's table on the screen: its format and entry count */
void volumes_format(char *text, size_t size, const struct parts_result *parts,
		    bool present);

#endif
