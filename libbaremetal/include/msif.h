/* SPDX-License-Identifier: MIT */
#ifndef MSIF_H
#define MSIF_H

#include <stdint.h>

#define MSIF_SECTOR_SIZE      512
/* Most sectors msif_read_sectors() and msif_write_sectors() move at once */
#define MSIF_MAX_SECTORS      65535
/* Alignment of the DMA sector buffers and of the descriptor table */
#define MSIF_DMA_ALIGN	      64
/* Sectors one DMA descriptor moves, 128 KiB */
#define MSIF_DMA_DESC_SECTORS 256
/* The descriptors that a transfer of MSIF_MAX_SECTORS uses */
#define MSIF_DMA_MAX_DESCRIPTORS \
	((MSIF_MAX_SECTORS + MSIF_DMA_DESC_SECTORS - 1) / MSIF_DMA_DESC_SECTORS)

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
	/* The card failed the authentication, its MAC did not match */
	MSIF_ERROR_AUTH = -7,
	/* Not a Memory Stick PRO storage card, or its attributes are odd */
	MSIF_ERROR_UNSUPPORTED = -8,
	/* syscon did not switch the supply of the card */
	MSIF_ERROR_POWER = -9,
};

/* What msif_get_info() reads from the card */
struct msif_info {
	uint32_t write_protected;
	uint32_t sectors; /* The user area, in MSIF_SECTOR_SIZE sectors */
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

/*
 * A DMA descriptor of the sector channel. The channel follows next, a
 * physical address, until a descriptor without a next.
 */
struct msif_dma_desc {
	uint32_t addr;
	uint32_t next;
	uint32_t control;
};

/* The interface config the board needs on each SoC revision */
struct msif_config {
	uint32_t soc_rev0;
	uint32_t soc_rev1;
};

/* The memory card interface, msif_init() fills it in */
struct msif_device {
	bool dma; /* Sector transfers by DMA, see msif_set_dma() */
	/* The caller's DMA table, see msif_set_dma_descriptors() */
	struct msif_dma_desc *dma_desc;
	uint32_t dma_desc_count;
};

/* Reset the interface and start its clock, DMA is on by default */
void msif_init(struct msif_device *dev);
/* Start following the card detect, a card already in counts as inserted */
void msif_detect_init(struct msif_detect *detect);
/*
 * Follow the card detect without waiting. A card that goes, even one put
 * back between two polls, brings the slot back to empty at once. The caller
 * then turns it off with syscon_msif_set_power(false). The result is in
 * detect->state.
 */
void msif_detect_poll(struct msif_detect *detect);
/*
 * Power cycle the card through syscon, reset it, switch it to the 4 bit
 * parallel bus and authenticate it. The card stays powered afterwards, turn
 * it off with syscon_msif_set_power(false) when done. Returns MSIF_OK or a
 * negative enum msif_error: MSIF_ERROR_UNSUPPORTED for a card that is not
 * Memory Stick PRO storage, MSIF_ERROR_AUTH for one that failed the
 * authentication.
 */
[[nodiscard]] int msif_setup(void);
/*
 * Read the write protection and the capacity after msif_setup(). Returns
 * MSIF_OK or a negative enum msif_error, MSIF_ERROR_UNSUPPORTED when the
 * card's attributes do not give a capacity. The fields not read are 0 then.
 */
[[nodiscard]] int msif_get_info(struct msif_info *info);
/*
 * One sector through the FIFO, buff may have any alignment. Like the
 * functions below, they return MSIF_OK or a negative enum msif_error.
 */
[[nodiscard]] int msif_read_sector(uint32_t sector, void *buff);
[[nodiscard]] int msif_write_sector(uint32_t sector, const void *buff);
/*
 * Read count sectors, at most MSIF_MAX_SECTORS, into buff, with the
 * sequencer and DMA once the device has descriptors.
 * Call after msif_setup(), which leaves the card on a parallel bus, and from
 * one core at a time. A buff that is not MSIF_DMA_ALIGN aligned goes
 * through the FIFO, one sector at a time. A count of 0 returns MSIF_OK
 * without touching buff. Returns MSIF_ERROR_ARGUMENT on a bad
 * argument, and MSIF_ERROR_TIMEOUT, MSIF_ERROR_CRC, MSIF_ERROR_CARD or
 * MSIF_ERROR_BUSY on a failed command. After a failed command part of the
 * sectors may have moved, and msif_setup() should run again before the next
 * transfer.
 */
[[nodiscard]] int msif_read_sectors(const struct msif_device *dev,
				    uint32_t sector, uint32_t count,
				    void *buff);
/*
 * The same for a write from buff. A write protected card gets
 * MSIF_ERROR_WRITE_PROTECTED before any data moves, msif_write_sector()
 * checks the same. A failed write may have changed some of the sectors.
 */
[[nodiscard]] int msif_write_sectors(const struct msif_device *dev,
				     uint32_t sector, uint32_t count,
				     const void *buff);
/*
 * Give the device count DMA descriptors for its sector transfers, after
 * msif_init(). The table stays the caller's: it must be MSIF_DMA_ALIGN
 * aligned, reachable by the DMA and valid while the device is used, and
 * one transfer at a time fills it. A command moves up to count *
 * MSIF_DMA_DESC_SECTORS sectors, more than MSIF_DMA_MAX_DESCRIPTORS are not
 * used. A null desc goes back to the FIFO. Returns MSIF_OK, or
 * MSIF_ERROR_ARGUMENT for a table that is empty or not aligned.
 */
[[nodiscard]] int msif_set_dma_descriptors(struct msif_device *dev,
					   struct msif_dma_desc *desc,
					   uint32_t count);
/*
 * DMA for msif_read_sectors() and msif_write_sectors() once the device has
 * descriptors, the default. When off they go through the FIFO, one sector
 * at a time.
 */
void msif_set_dma(struct msif_device *dev, bool enabled);
/* One page of MSIF_SECTOR_SIZE bytes of the attributes, address counts pages */
[[nodiscard]] int msif_read_atrb(uint32_t address, void *buff);
/* size is 32, 64, 128 or 256, else MSIF_ERROR_ARGUMENT */
[[nodiscard]] int msif_read_short_data(uint8_t cmd, void *buff, uint32_t size);
[[nodiscard]] int msif_write_short_data(uint8_t cmd, const void *buff,
					uint32_t size);

#endif
