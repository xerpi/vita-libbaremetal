/* SPDX-License-Identifier: MIT */
#ifndef MSIF_H
#define MSIF_H

#include <stdbool.h>
#include <stdint.h>

#define MS_SECTOR_SIZE 512
/* Buffer alignment of the DMA sector transfers */
#define MSIF_DMA_ALIGN 64

struct msif_info {
	uint32_t unk00;
	uint32_t write_protected;
	uint32_t unk08;
	uint32_t unk0C;
	uint32_t unk10;
	uint32_t unk14;
	uint32_t unk18;
	uint32_t unk1C;
	uint32_t unk20;
	uint32_t unk24;
	uint32_t unk28;
	uint32_t unk2C;
	uint32_t unk30;
	uint32_t unk34;
};

void msif_init(void);
void msif_setup(const uint8_t key[32]);
void msif_get_info(struct msif_info *info);
void msif_read_sector(uint32_t sector, void *buff);
void msif_write_sector(uint32_t sector, const void *buff);
/*
 * Read count sectors, at most 65535, into buff, with the sequencer and DMA
 * unless msif_set_dma_enabled() turned that off.
 * Call after msif_setup(), which leaves the card on a parallel bus, and from
 * one core at a time. buff must be MSIF_DMA_ALIGN aligned. A count of 0
 * returns 0 without touching buff. Returns -1 on a bad argument or a failed
 * command. After a failed command part of the sectors may have moved, and
 * msif_setup() should run again before the next transfer.
 */
int msif_read_sectors(uint32_t sector, uint32_t count, void *buff);
/*
 * The same for a write from buff. A failed write may have changed some of
 * the sectors.
 */
int msif_write_sectors(uint32_t sector, uint32_t count, const void *buff);
/*
 * DMA for msif_read_sectors() and msif_write_sectors(), on by default. When
 * off they go through the FIFO, one sector at a time.
 */
void msif_set_dma_enabled(bool enabled);
void msif_read_atrb(uint32_t address, void *buff);
void msif_read_short_data(uint8_t cmd, void *buff, uint32_t size);
void msif_write_short_data(uint8_t cmd, const void *buff, uint32_t size);

#endif
