/* SPDX-License-Identifier: MIT */
#ifndef FAT_H
#define FAT_H

#include <stdint.h>
#include "ff.h"
#include "msif.h"
#include "sdif.h"
#include "usb_storage.h"

/*
 * A volume on a block device for FatFs: the sectors of one partition, or of
 * the whole device when it has no partition table
 */
struct fat_disk {
	/* Move count sectors from sector of the device, 0 or negative */
	int (*read)(const void *ctx, uint32_t sector, uint32_t count,
		    void *buf);
	/* Null on a read only disk */
	int (*write)(const void *ctx, uint32_t sector, uint32_t count,
		     const void *buf);
	/* Make the writes stick, null when write() does that by itself */
	int (*sync)(const void *ctx);
	const void *ctx;
	uint32_t start;	  /* First sector of the volume on the device */
	uint32_t sectors; /* Its length */
};

/* A disk on the card of a host that sdif_init() set up */
void fat_disk_sdif(struct fat_disk *disk, const struct sdif_device *dev,
		   uint32_t start, uint32_t sectors);
/* A disk on the memory card, after msif_setup() */
void fat_disk_msif(struct fat_disk *disk, const struct msif_device *dev,
		   uint32_t start, uint32_t sectors);
/* A disk on a USB stick with 512 byte sectors, after usb_storage_init() */
void fat_disk_usb(struct fat_disk *disk, struct usb_storage *storage,
		  uint32_t start, uint32_t sectors);

/*
 * Make disk the drive number drive, "0:" to "3:" in FatFs paths, so that
 * f_mount() can mount it. The disk stays the caller's and must stay valid
 * until fat_detach(). Returns 0, or -1 for a drive past FF_VOLUMES.
 */
[[nodiscard]] int fat_attach(uint8_t drive, const struct fat_disk *disk);
void fat_detach(uint8_t drive);

#endif
