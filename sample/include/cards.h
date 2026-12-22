/* SPDX-License-Identifier: MIT */
#ifndef CARDS_H
#define CARDS_H

#include <stdint.h>
#include <baremetal/msif.h>
#include <baremetal/sdif.h>
#include "screen.h"
#include "volumes.h"

/* What the memory card bring-up found */
struct ms_result {
	bool powered;
	uint32_t sectors; /* 0 if the card did not say */
	struct parts_result parts;
};

/* What the eMMC bring-up found */
struct emmc_result {
	int ret;
	uint32_t sectors;
	uint32_t clock_hz;
	uint8_t bus_width;
	bool same; /* The DMA read matched the FIFO read */
	struct parts_result parts;
};

/* What sdif_init() found on a host with a removable or SDIO card */
struct card_result {
	int ret;
	bool inserted;
	struct sdif_device dev;
	struct parts_result parts;
};

struct cards {
	struct ms_result ms;
	struct emmc_result emmc;
	struct card_result gc;
	struct card_result wlan;
	/* The memory card and the game card can come and go */
	struct msif_detect ms_detect;
	struct sdif_detect gc_detect;
};

/*
 * Bring up the memory card, the eMMC, the game card slot and the WLAN/BT
 * chip, and log what they hold
 */
void cards_probe(struct cards *cards);
/* Their lines of the fixed info */
void cards_draw_info(const struct screen *screen, const struct cards *cards);
/*
 * Follow the memory card and the game card slots. A card that goes is
 * powered down, a new one is brought up, and their lines are drawn again.
 */
void cards_poll(const struct screen *screen, struct cards *cards);
/*
 * Power the memory card down, so that the system software finds it
 * unauthenticated after the reset
 */
void cards_fini(const struct cards *cards);

#endif
