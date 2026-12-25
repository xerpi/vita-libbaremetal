/* SPDX-License-Identifier: MIT */
#include "dmac.h"
#include "timer.h"
#include "utils.h"

/* The controller reads 32 bytes at a multiple of 32 */
static_assert(sizeof(struct dmac_tag) == 32 && alignof(struct dmac_tag) == 32);

/* A block takes some microseconds */
#define DMAC_STOP_TIMEOUT_US 1000

void dmac_tag_to_device(struct dmac_tag *tag, const struct dmac_device *device,
			const void *source, uint32_t size,
			const struct dmac_tag *next)
{
	*tag = (struct dmac_tag){
		.source = (uint32_t)source,
		.destination = device->address,
		/* The data register is seen at four words in a row */
		.length = FIELD_PREP(DMAC_LENGTH_BYTES_MASK, size) |
			  FIELD_PREP(DMAC4_LENGTH_DESTINATION_WRAP_MASK,
				     DMAC4_LENGTH_WRAP_16_BYTES),
		.command = DMAC_COMMAND_COPY |
			   FIELD_PREP(DMAC_COMMAND_DESTINATION_REQUEST_MASK,
				      device->request),
		.block_size = device->block_size << 16 | device->block_size,
		.next = next ? (uint32_t)next : DMAC_CHAIN_END,
	};
}

void dmac_start(void *channel, const struct dmac_tag *tag)
{
	write32(DMAC_INTERRUPT_DONE | DMAC_INTERRUPT_ERROR,
		channel + DMAC_REG_INTERRUPT);
	dsb();
	write32((uint32_t)tag, channel + DMAC_REG_CHAIN);
	dsb();
}

int dmac_stop(void *channel)
{
	write32(0, channel + DMAC_REG_START);
	dsb();

	return POLL_UNTIL_US(!dmac_is_busy(channel), DMAC_STOP_TIMEOUT_US) ? 0
									   : -1;
}

bool dmac_is_busy(const void *channel)
{
	return read32(channel + DMAC_REG_STATUS) & DMAC_STATUS_BUSY;
}

uint32_t dmac_get_remaining(const void *channel)
{
	return FIELD_GET(DMAC_LENGTH_BYTES_MASK,
			 read32(channel + DMAC_REG_CURRENT_LENGTH));
}
