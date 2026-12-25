/* SPDX-License-Identifier: MIT */
#ifndef DMAC_H
#define DMAC_H

#include <stdint.h>
#include "dmac_regs.h"

/*
 * Transfers of the DMA controllers in the background. A channel is the address of its
 * registers, DMAC4_BASE + DMAC_CHANNEL(n) for example. It takes a chain of tags, which stay
 * where they are until the channel is done. A tag whose next one is itself goes on until
 * dmac_stop(). Tags and data have to be in memory all bus masters see, not in a cache.
 */

/* The data register of a device behind controller 4 that asks for each block */
struct dmac_device {
	uint32_t address;
	uint32_t request;    /* DMAC4_REQUEST_* */
	uint32_t block_size; /* Bytes it takes for each request */
};

/*
 * Fill a tag that sends size bytes from memory to a device. next is the tag after it, or
 * nullptr at the end of the chain.
 */
void dmac_tag_to_device(struct dmac_tag *tag, const struct dmac_device *device,
			const void *source, uint32_t size,
			const struct dmac_tag *next);
/* Start a chain on a channel that is not busy */
void dmac_start(void *channel, const struct dmac_tag *tag);
/* Stop at the end of the running block. -1 when the channel stays busy */
[[nodiscard]] int dmac_stop(void *channel);
bool dmac_is_busy(const void *channel);
/* The bytes the current tag has left. 0xFFFFFF for a moment between two tags */
uint32_t dmac_get_remaining(const void *channel);

#endif
