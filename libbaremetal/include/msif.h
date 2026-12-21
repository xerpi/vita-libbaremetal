/* SPDX-License-Identifier: MIT */
#ifndef MSIF_H
#define MSIF_H

#include <stdbool.h>
#include <stdint.h>

#define MSIF_SECTOR_SIZE 512
/* Buffer alignment of the DMA sector transfers */
#define MSIF_DMA_ALIGN	 64

/* The values the msif functions return as an int, the errors are negative */
enum msif_error {
	MSIF_OK = 0,
	/* A bad argument, nothing was sent */
	MSIF_ERROR_ARGUMENT = -1,
	/* The card or the interface did not answer in time */
	MSIF_ERROR_TIMEOUT = -2,
	/* A TPC came back with a CRC error */
	MSIF_ERROR_CRC = -3,
	/* The card failed or refused the command */
	MSIF_ERROR_CARD = -4,
	/* The sequencer still holds an earlier command */
	MSIF_ERROR_BUSY = -5,
	/* The card is write protected, nothing was written */
	MSIF_ERROR_WRITE_PROTECTED = -6,
};

/* What msif_get_info() reads from the card status */
struct msif_info {
	uint32_t write_protected;
};

/* What msif_detect_poll() saw on the memory card slot */
enum msif_detect_state {
	MSIF_CARD_EMPTY,
	MSIF_CARD_DEBOUNCE, /* A card came, waiting for it to settle */
	MSIF_CARD_INSERTED, /* It stayed, msif_setup() can bring it up */
};

struct msif_detect {
	enum msif_detect_state state;
	uint32_t since_us; /* timer_get_us() when the state began */
	uint32_t inserts;  /* Cards that stayed through the debounce */
};

/* The memory card interface, msif_init() fills it in */
struct msif_device {
	bool dma; /* Sector transfers by DMA, see msif_set_dma() */
};

/* Reset the interface and start its clock, DMA is on by default */
void msif_init(struct msif_device *dev);
/* Start following the card detect, a card already in counts as inserted */
void msif_detect_init(struct msif_detect *detect);
/*
 * Follow the card detect without waiting. A card that goes, even one put
 * back between two polls, brings the slot back to empty at once. The caller
 * then turns it off with syscon_msif_set_power(false).
 */
enum msif_detect_state msif_detect_poll(struct msif_detect *detect);
/*
 * Power cycle the card through syscon, reset it, switch it to the 4 bit
 * parallel bus and authenticate it. The card stays powered afterwards, turn
 * it off with syscon_msif_set_power(false) when done. Returns MSIF_OK or a
 * negative enum msif_error.
 */
int msif_setup(const uint8_t key[32]);
/*
 * Read the card status after msif_setup(). Only write_protected is filled in
 * for now, the other fields read 0. Returns MSIF_OK or a negative enum
 * msif_error.
 */
int msif_get_info(struct msif_info *info);
/*
 * One sector through the FIFO, buff may have any alignment. Like the
 * functions below, they return MSIF_OK or a negative enum msif_error.
 */
int msif_read_sector(uint32_t sector, void *buff);
int msif_write_sector(uint32_t sector, const void *buff);
/*
 * Read count sectors, at most 65535, into buff, with the sequencer and DMA
 * unless msif_set_dma() turned that off.
 * Call after msif_setup(), which leaves the card on a parallel bus, and from
 * one core at a time. A buff that is not MSIF_DMA_ALIGN aligned goes
 * through the FIFO, one sector at a time. A count of 0 returns MSIF_OK
 * without touching buff. Returns MSIF_ERROR_ARGUMENT on a bad
 * argument, and MSIF_ERROR_TIMEOUT, MSIF_ERROR_CRC, MSIF_ERROR_CARD or
 * MSIF_ERROR_BUSY on a failed command. After a failed command part of the
 * sectors may have moved, and msif_setup() should run again before the next
 * transfer.
 */
int msif_read_sectors(const struct msif_device *dev, uint32_t sector,
		      uint32_t count, void *buff);
/*
 * The same for a write from buff. A write protected card gets
 * MSIF_ERROR_WRITE_PROTECTED before any data moves, msif_write_sector()
 * checks the same. A failed write may have changed some of the sectors.
 */
int msif_write_sectors(const struct msif_device *dev, uint32_t sector,
		       uint32_t count, const void *buff);
/*
 * DMA for msif_read_sectors() and msif_write_sectors(), on by default. When
 * off they go through the FIFO, one sector at a time.
 */
void msif_set_dma(struct msif_device *dev, bool enabled);
int msif_read_atrb(uint32_t address, void *buff);
/* size is 32, 64, 128 or 256, else MSIF_ERROR_ARGUMENT */
int msif_read_short_data(uint8_t cmd, void *buff, uint32_t size);
int msif_write_short_data(uint8_t cmd, const void *buff, uint32_t size);

#endif
