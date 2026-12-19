/* SPDX-License-Identifier: MIT */
#ifndef SDIF_H
#define SDIF_H

#include <stdint.h>
#include "mmc.h"
#include "sdhci.h"

enum sdif_error {
	SDIF_ERROR_OK = 0,
	SDIF_ERROR_COMM = -1,
	SDIF_ERROR_TIMEOUT = -2,
	SDIF_ERROR_NOTSUPP = -3,
	SDIF_ERROR_INVALID_HOST = -4,
	SDIF_ERROR_ARGUMENT = -5
};

#define SDIF_SECTOR_SIZE 512

enum sdif_host {
	SDIF_HOST_EMMC = 0,
	SDIF_HOST_GC = 1,
	SDIF_HOST_WLAN_BT = 2,
	SDIF_HOST_MICRO_SD = 3,
	SDIF_HOST__MAX
};

/* One host and the card on it, filled in by sdif_init() */
struct sdif_device {
	enum sdif_host host;
	uint32_t voltages; /* MMC_VDD_* the host supplies */
	uint32_t version;  /* SD_VERSION_* of an SD card */
	uint32_t ocr;	   /* The eMMC OCR, MMC_OCR_ACCESS_SECTOR and more */
	uint32_t cid[4];   /* Card identification, CID bits 127:96 first */
	uint32_t csd[4];   /* Card specific data, CSD bits 127:96 first */
	uint32_t sectors;  /* Size of the eMMC user area in 512 byte sectors */
	uint8_t card_type; /* EXT_CSD CARD_TYPE, the eMMC bus speeds */
	uint32_t clock_hz; /* The eMMC bus clock after sdif_init() */
	uint8_t bus_width; /* And its width, 1 or 8 bits */
	uint16_t rca;	   /* Relative card address of the selected eMMC */
};

int sdif_init(struct sdif_device *dev, enum sdif_host host);
bool sdif_is_card_inserted(enum sdif_host host);
/*
 * Read count sectors of the eMMC user area into buf, after sdif_init(). buf
 * may have any alignment. A count of 0 returns SDIF_ERROR_OK, a range past
 * the end SDIF_ERROR_ARGUMENT.
 */
int sdif_read_sectors(const struct sdif_device *dev, uint32_t sector,
		      uint32_t count, void *buf);
/*
 * Write count sectors of the eMMC user area from buf, after sdif_init(), and
 * wait until the eMMC has programmed them. Same rules as sdif_read_sectors().
 */
int sdif_write_sectors(const struct sdif_device *dev, uint32_t sector,
		       uint32_t count, const void *buf);

#endif
