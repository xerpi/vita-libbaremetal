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
	SDIF_ERROR_ARGUMENT = -5,
	/* The slot supply did not come on yet, try again later */
	SDIF_ERROR_BUSY = -6
};

#define SDIF_SECTOR_SIZE 512

/* Most sectors one command moves, the block count register has 16 bits */
#define SDIF_MAX_BLOCKS 65535
/* Most ADMA2 descriptors one command can use, of 64 KiB each */
#define SDIF_DMA_MAX_DESCRIPTORS                                          \
	((SDIF_MAX_BLOCKS * SDIF_SECTOR_SIZE + SDHCI_ADMA2_MAX_LEN - 1) / \
	 SDHCI_ADMA2_MAX_LEN)

/* The kinds of card a slot takes */
#define SDIF_SLOT_MMC  (1 << 0)
#define SDIF_SLOT_SD   (1 << 1)
#define SDIF_SLOT_SDIO (1 << 2)

/* No pervasive setting for this host */
#define SDIF_NO_SETTING (-1)

enum sdif_host {
	SDIF_HOST_EMMC = 0,
	SDIF_HOST_GC = 1,
	SDIF_HOST_WLAN_BT = 2,
	SDIF_HOST_MICRO_SD = 3,
	SDIF_HOST__MAX
};

/*
 * What the board has on a host. The controllers are all the same and report
 * the same capabilities, so this is what tells them apart.
 */
struct sdif_slot {
	uint32_t voltages;  /* MMC_VDD_* the slot supplies */
	uint8_t cards;	    /* SDIF_SLOT_* */
	bool non_removable; /* Soldered on, the card is always there */
	uint8_t bus_width;  /* Data lines wired to the card, 4 or 8 */
	/*
	 * Switches the slot supply, when it does not come with the board.
	 * Negative when it did not switch.
	 */
	int (*set_power)(bool enable);
	/* Pervasive config on SoC revision 0 and mode on revision 1 */
	int16_t config_rev0;
	int8_t mode_rev1;
	/* The mode once a card answered as an SD card, 0 to keep mode_rev1 */
	int8_t sd_mode_rev1;
};

/* Options of sdif_init_flags() */
/*
 * Always reset the eMMC host in hardware. Without this, sdif_init() reads its
 * state first and leaves the reset out when the code that ran before left the
 * host working. The card is identified again in any case.
 */
#define SDIF_INIT_FORCE_RESET (1 << 0)
/*
 * Stop the card clock between commands to save power. Not on the WLAN/BT
 * host, an SDIO card needs the clock for its interrupts.
 */
#define SDIF_INIT_GATE_CLOCK  (1 << 1)

/* One host and the card on it, filled in by sdif_init() */
struct sdif_device {
	enum sdif_host host;
	uint32_t flags;	   /* SDIF_INIT_* */
	bool ready;	   /* The card is up */
	bool sd_mode;	   /* The slot is in its mode for SD cards */
	uint32_t voltages; /* MMC_VDD_* the host supplies */
	uint32_t version;  /* SD_VERSION() of an SD card, from its SCR */
	uint32_t ocr;	   /* The MMC or SDIO OCR, MMC_OCR_* and more */
	uint32_t cid[4];   /* Card identification, CID bits 127:96 first */
	uint32_t csd[4];   /* Card specific data, CSD bits 127:96 first */
	uint8_t scr[SD_SCR_SIZE]; /* SD configuration, as the card sent it */
	uint32_t sectors;    /* MMC user area or SD card, in 512 byte sectors */
	uint8_t card_type;   /* EXT_CSD CARD_TYPE, the MMC bus speeds */
	uint8_t ext_csd_rev; /* EXT_CSD_REV, the MMC spec version */
	uint32_t clock_hz;   /* The bus clock after sdif_init() */
	uint8_t bus_width;   /* And its width, 1, 4 or 8 bits */
	uint16_t rca;	     /* Relative card address of the selected card */
	uint8_t functions;   /* SDIO functions besides function 0 */
	uint16_t vendor;     /* SDIO manufacturer id, from the CIS */
	uint16_t device;     /* SDIO card id, from the CIS */
	bool dma;	     /* Sector transfers by ADMA2, see sdif_set_dma() */
	/* The caller's ADMA2 table, see sdif_set_dma_descriptors() */
	struct sdhci_adma2_desc *dma_desc;
	uint32_t dma_desc_count;
};

/* The card identification in the CID, see sdif_get_cid() */
struct sdif_cid {
	uint8_t manufacturer;
	uint16_t oem;
	char name[7];	  /* 5 characters on SD cards, 6 on MMC */
	uint8_t revision; /* Major in the high nibble, minor in the low */
	uint32_t serial;
	uint16_t year;
	uint8_t month;
};

/* What sdif_detect_poll() saw on a slot with a removable card */
enum sdif_detect_state {
	SDIF_CARD_EMPTY,
	SDIF_CARD_DEBOUNCE, /* A card came, waiting for it to settle */
	SDIF_CARD_INSERTED, /* It stayed, sdif_init() can bring it up */
};

struct sdif_detect {
	enum sdif_host host;
	enum sdif_detect_state state;
	uint32_t since_us;   /* timer_get_us() when the state began */
	uint32_t removed_us; /* And when the last card went */
	bool removed;	     /* A card went since sdif_detect_init() */
	uint32_t inserts;    /* Cards that stayed through the debounce */
};

[[nodiscard]] int sdif_init(struct sdif_device *dev, enum sdif_host host);
/* The same with SDIF_INIT_* options, sdif_init() uses none */
[[nodiscard]] int sdif_init_flags(struct sdif_device *dev, enum sdif_host host,
				  uint32_t flags);
bool sdif_is_card_inserted(enum sdif_host host);
/* Decode the CID of the card sdif_init() brought up, SD or MMC */
void sdif_get_cid(const struct sdif_device *dev, struct sdif_cid *cid);
/* Turn the card clock and the slot power off, sdif_init() turns them on */
void sdif_power_off(enum sdif_host host);
/*
 * Make the card detect follow inserted instead of the pin, to test the
 * insert and remove handling without touching the slot. A reset of the
 * host, as sdif_init() does, goes back to the pin.
 */
void sdif_set_card_detect_test(enum sdif_host host, bool enable, bool inserted);
/*
 * Start following the card detect of a host that sdif_init() set up. A
 * card already in counts as inserted.
 */
void sdif_detect_init(struct sdif_detect *detect, enum sdif_host host);
/*
 * Follow the card detect without waiting. A card that goes brings the slot
 * back to empty at once, the caller then powers it down with
 * sdif_power_off(). On a slot with its own supply, a card that comes back
 * stays in debounce until that supply had time to turn off, so that
 * sdif_init() can turn it on again at once. The result is in detect->state.
 */
void sdif_detect_poll(struct sdif_detect *detect);
/*
 * Give the device count ADMA2 descriptors for its sector transfers, after
 * sdif_init(). The table stays the caller's: it must be 4 byte aligned,
 * reachable by the DMA and valid while the device is used, and one transfer
 * at a time fills it. A command moves up to count * 128 sectors, more than
 * SDIF_DMA_MAX_DESCRIPTORS are not used. A null desc goes back to the FIFO.
 */
[[nodiscard]] int sdif_set_dma_descriptors(struct sdif_device *dev,
					   struct sdhci_adma2_desc *desc,
					   uint32_t count);
/*
 * Move sectors by ADMA2 once the device has descriptors, the default, or
 * through the FIFO. Buffers that are not 4 byte aligned always go through
 * the FIFO.
 */
void sdif_set_dma(struct sdif_device *dev, bool enabled);
/*
 * Read or write one byte of an SDIO function by CMD52, after sdif_init()
 * found an SDIO card. Function 0 holds the CCCR, the FBRs and the CIS.
 * A function past 7 or an address past 0x1FFFF is SDIF_ERROR_ARGUMENT.
 */
[[nodiscard]] int sdif_io_read_byte(const struct sdif_device *dev,
				    uint8_t function, uint32_t addr,
				    uint8_t *value);
[[nodiscard]] int sdif_io_write_byte(const struct sdif_device *dev,
				     uint8_t function, uint32_t addr,
				     uint8_t value);
/*
 * Read count sectors of the MMC user area or SD card into buf, after sdif_init(). buf
 * may have any alignment. A count of 0 returns SDIF_ERROR_OK, a range past
 * the end SDIF_ERROR_ARGUMENT.
 */
[[nodiscard]] int sdif_read_sectors(const struct sdif_device *dev,
				    uint32_t sector, uint32_t count, void *buf);
/*
 * Write count sectors of the MMC user area or SD card from buf, after
 * sdif_init(), and wait until the card has programmed them. Same rules as sdif_read_sectors().
 */
[[nodiscard]] int sdif_write_sectors(const struct sdif_device *dev,
				     uint32_t sector, uint32_t count,
				     const void *buf);

#endif
