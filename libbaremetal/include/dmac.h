/* SPDX-License-Identifier: MIT */
#ifndef DMAC_H
#define DMAC_H

#include <stdint.h>
#include "utils.h"

/*
 * The DMA controllers. 0 to 3 are for copies, 4 has 16 channels and works with the sound
 * blocks, 5 also has AES, DES, hashes and random numbers. 0 to 4 follow the main bus, 5
 * PERVASIVE_BASECLK_REG_DMAC5. A sixth one at 0xE50C0000 is only in development kits.
 *
 * A single transfer: write 0 to START, 3 to INTERRUPT, then the first seven words, then 1
 * to START, and wait until STATUS is 0. A chain: write the address of its first tag to
 * CHAIN instead. The controllers do not see the caches of the ARM cores.
 *
 * Addresses and lengths can be any number of bytes, only the addresses of controller 4 have to
 * be multiples of 4. One copy from or to an address between those writes wrong bytes, and
 * after it all channels of 4 and 5 fail until the next reset of the console.
 *
 * An address where nothing answers keeps the channel busy for good. A stop does not help
 * then, only a reset of the console. Address 0 is a read error.
 *
 * All of them reach the memories and the registers of nearly all devices. 4 and 5 get an
 * error from I2C, from SDIF 1 to 3 and from the registers of controller 4 and 5.
 */
#define DMAC0_BASE ((void *)0xE3000000)
#define DMAC1_BASE ((void *)0xE3010000)
#define DMAC2_BASE ((void *)0xE5000000)
#define DMAC3_BASE ((void *)0xE5010000)
#define DMAC4_BASE ((void *)0xE0400000)
#define DMAC5_BASE ((void *)0xE0410000)

#define DMAC_CHANNELS	2
#define DMAC4_CHANNELS	16
#define DMAC_CHANNEL(n) (0x80 * (n)) /* Offset of a channel */

/*
 * A tag of a chain, the same words as the first eight registers of a channel. It needs the
 * alignment, the controller reads something else from an address between.
 */
struct [[gnu::aligned(32)]] dmac_tag {
	uint32_t source;
	uint32_t destination;
	uint32_t length;
	uint32_t command;
	uint32_t key_id;
	uint32_t iv;
	uint32_t block_size;
	uint32_t next; /* The next tag or DMAC_CHAIN_END. 0 is a tag error */
};

/* In the address of a tag, in CHAIN or next: read it through the data cache of the ARM */
#define DMAC_TAG_COHERENT BIT(0)

#define DMAC_CHAIN_END 0xFFFFFFFF

#define DMAC_REG_SOURCE		0x00
#define DMAC_REG_DESTINATION	0x04
#define DMAC_REG_LENGTH		0x08 /* Bytes in 23:0, DMAC4_LENGTH_* */
#define DMAC_REG_COMMAND	0x0C
#define DMAC_REG_KEY_ID		0x10 /* Slot of the key ring, DMAC5 */
#define DMAC_REG_IV		0x14 /* Address, DMAC5 */
#define DMAC_REG_BLOCK_SIZE	0x18 /* Source in 15:0, destination 31:16 */
#define DMAC_REG_START		0x1C /* 1 starts, 0 stops. Reads 0 */
#define DMAC_REG_CHAIN		0x20 /* A write starts the chain there */
#define DMAC_REG_STATUS		0x24
#define DMAC_REG_INTERRUPT	0x28
#define DMAC_REG_COHERENCY	0x2C /* DMAC_COHERENCY_* */
#define DMAC_REG_IV_COHERENCY	0x30 /* DMAC5_IV_COHERENCY_* */
#define DMAC_REG_FILL_VALUE	0x34 /* The word of a fill */
#define DMAC_REG_RANDOM		0x3C /* DMAC5, another number at each read */
/*
 * Where the transfer of the current tag is, also after a stop or an error. LENGTH has the
 * bytes that are left. The source can be a little ahead.
 */
#define DMAC_REG_CURRENT_SOURCE 0x40
#define DMAC_REG_CURRENT_DESTINATION 0x44
#define DMAC_REG_CURRENT_LENGTH	     0x48
#define DMAC_REG_CURRENT_TAG	     0x4C  /* Read only */
#define DMAC5_REG_KEY(n) (0x200 + 4 * (n)) /* Of channel 0, 8 words */

/*
 * COMMAND. DMAC0 to 4 only know the bits FILL and INTERRUPT, all operations of DMAC5
 * without FILL are copies there.
 *
 * Bits 2:0 of an operation are its kind and 5:3 the mode:
 *
 *   Mode         0     1       2       3    4          5            6            7
 *   1 encrypt    ECB   CBC     OFB     CFB  CTR        ECB          ECB          -
 *   2 decrypt    ECB   CBC     OFB     CFB  CTR        ECB          ECB          -
 *   3 hash       SHA1  SHA224  SHA256  MD5  HMAC SHA1  HMAC SHA224  HMAC SHA256  CMAC
 *   4            random numbers, all other modes fill
 *   0, 5, 6, 7   copy
 *
 * CFB feeds back whole blocks. The counter of CTR has 128 bits, little endian. HMAC always
 * takes a key of 256 bits, CMAC is AES also with the bit DES.
 *
 * The two with a - never end. A stop or a reset of the block does not free the channel then.
 *
 * What the ciphers write to IV at the end, a transfer can go on with it: CBC and CFB the last
 * block of the encrypted data, OFB the last output of the cipher, CTR the next counter.
 */
#define DMAC_COMMAND_OPERATION_MASK GENMASK(5, 0)
#define DMAC_COMMAND_COPY	    0x00
#define DMAC_COMMAND_FILL	    0x0C
#define DMAC5_COMMAND_RANDOM	    0x04
#define DMAC5_COMMAND_ENCRYPT_ECB   0x01
#define DMAC5_COMMAND_ENCRYPT_CBC   0x09
#define DMAC5_COMMAND_ENCRYPT_OFB   0x11
#define DMAC5_COMMAND_ENCRYPT_CFB   0x19
#define DMAC5_COMMAND_ENCRYPT_CTR   0x21
#define DMAC5_COMMAND_DECRYPT_ECB   0x02
#define DMAC5_COMMAND_DECRYPT_CBC   0x0A
#define DMAC5_COMMAND_DECRYPT_OFB   0x12
#define DMAC5_COMMAND_DECRYPT_CFB   0x1A
#define DMAC5_COMMAND_DECRYPT_CTR   0x22
#define DMAC5_COMMAND_SHA1	    0x03
#define DMAC5_COMMAND_SHA224	    0x0B
#define DMAC5_COMMAND_SHA256	    0x13
#define DMAC5_COMMAND_MD5	    0x1B
#define DMAC5_COMMAND_HMAC_SHA1	    0x23
#define DMAC5_COMMAND_HMAC_SHA224   0x2B
#define DMAC5_COMMAND_HMAC_SHA256   0x33
#define DMAC5_COMMAND_CMAC	    0x3B
/* DES for AES. It only has ECB and CBC, the other modes are ECB. Its IV has 8 bytes */
#define DMAC5_COMMAND_DES	    BIT(6)
#define DMAC5_COMMAND_KEY_REGISTERS BIT(7) /* DMAC5_REG_KEY for the key ring */
/* 192 is triple DES with three keys, the others are single DES. AES takes 64 as 128 */
#define DMAC5_COMMAND_KEY_SIZE_MASK GENMASK(9, 8)
#define DMAC5_COMMAND_KEY_SIZE_64   0
#define DMAC5_COMMAND_KEY_SIZE_128  1
#define DMAC5_COMMAND_KEY_SIZE_192  2
#define DMAC5_COMMAND_KEY_SIZE_256  3
/*
 * A hash, HMAC or CMAC in pieces, with its state at the address in IV. The first piece needs
 * nothing there. The state is 32 bytes and then the length so far in bits, for MD5 it is 16
 * bytes and the length, for CMAC only 16 bytes.
 */
#define DMAC5_COMMAND_HASH_PIECE_MASK GENMASK(11, 10)
#define DMAC5_COMMAND_HASH_WHOLE      0
#define DMAC5_COMMAND_HASH_FIRST      1
#define DMAC5_COMMAND_HASH_LAST	      2 /* Writes the result */
#define DMAC5_COMMAND_HASH_MIDDLE     3
#define DMAC_COMMAND_INTERRUPT	      BIT(12) /* At the end of this tag */
#define DMAC_COMMAND_UNK_13 BIT(13) /* No effect found, also with a request */
/*
 * The device that asks for each block of BLOCK_SIZE, DMAC4_REQUEST_*. 0 does not wait, and
 * a request that never comes leaves the channel busy until it is stopped. Of 0 to 5 only
 * controller 4 has them, and only for a side with an address wrap in LENGTH. The length has
 * to be a multiple of the block then, or the channel stays busy after the last bytes.
 */
#define DMAC_COMMAND_SOURCE_REQUEST_MASK      GENMASK(18, 14)
#define DMAC_COMMAND_DESTINATION_REQUEST_MASK GENMASK(23, 19)
/* Accesses through the caches of the ARM, with the signals in COHERENCY */
#define DMAC_COMMAND_COHERENT_SOURCE	      BIT(24)
#define DMAC_COMMAND_COHERENT_DESTINATION     BIT(25)
#define DMAC5_COMMAND_COHERENT_IV_READ	      BIT(26)
#define DMAC5_COMMAND_COHERENT_IV_WRITE	      BIT(27)

/*
 * COHERENCY and IV_COHERENCY, signals for the coherency port of the Cortex-A9. Each field has
 * AxCACHE in its bits 3:0 and AxUSER in 8:4. The data cache is only looked at when the
 * cacheable bit of AxCACHE and the shared bit of AxUSER are both set, DMAC_COHERENCY_SNOOP.
 */
#define DMAC_COHERENCY_SOURCE_MASK	GENMASK(8, 0)
#define DMAC_COHERENCY_DESTINATION_MASK GENMASK(17, 9)
#define DMAC_COHERENCY_TAG_MASK		GENMASK(26, 18)
#define DMAC5_IV_COHERENCY_READ_MASK	GENMASK(8, 0)
#define DMAC5_IV_COHERENCY_WRITE_MASK	GENMASK(24, 16)
#define DMAC_COHERENCY_CACHE_MASK	GENMASK(3, 0) /* In each field */
#define DMAC_COHERENCY_USER_MASK	GENMASK(8, 4)
#define DMAC_COHERENCY_SNOOP		(BIT(1) | BIT(4))

/*
 * LENGTH of controller 4: an address goes back to its start after 1 << (value - 1) bytes for
 * 1 to 5 and after 64 bytes from 6 on, for the data register of a device. 0 for memory.
 * A block of BLOCK_SIZE smaller than that leaves the channel busy after the last byte,
 * until it is stopped.
 */
#define DMAC_LENGTH_BYTES_MASK		   GENMASK(23, 0)
#define DMAC4_LENGTH_SOURCE_WRAP_MASK	   GENMASK(27, 24)
#define DMAC4_LENGTH_DESTINATION_WRAP_MASK GENMASK(31, 28)
#define DMAC4_LENGTH_WRAP_1_BYTE	   1
#define DMAC4_LENGTH_WRAP_16_BYTES	   5

/*
 * The requests are in the order of the clock gates in PERVASIVE_GATE: first the UARTs from
 * 0x120 on, then the sound blocks from 0xC0 on (I2S port 5 is before 4 there). 1 to 5 have
 * the place of SPI 0 to 2 and I2C 0 and 1, but never come, also not while those are busy.
 * Nor do 16, 17 and 19, the places of the I2S ports 3, 5 and 6, and 28 to 31.
 *
 * Without a request a transfer to a FIFO works too, as long as all of it fits. With a wrap of
 * 1 byte each byte is one word of the FIFO, with 4 bytes each word.
 */

/*
 * Port n, received bytes as the source and room to send as the destination. The wrap is 1 byte.
 * To receive, a block has to be as large as the trigger of the RX FIFO.
 */
#define DMAC4_REQUEST_UART(n)		    (6 + (n))
/* As the source, a block is 128 bytes */
#define DMAC4_REQUEST_I2S0		    13
#define DMAC4_REQUEST_I2S1		    14
#define DMAC4_REQUEST_I2S2		    15
/* As the destination, a block is 128 bytes, or 256 for S/PDIF */
#define DMAC4_REQUEST_I2S4		    18
#define DMAC4_REQUEST_I2S7		    20
#define DMAC4_REQUEST_SPDIF		    27
/* Converter n of src.h, inputs are a destination and outputs a source, 16 or 32 bytes */
#define DMAC4_REQUEST_SRC_INPUT(n, input)   (21 + 2 * (n) + (input))
#define DMAC4_REQUEST_SRC_OUTPUT(n, output) (21 + 2 * (n) + (output))

#define DMAC_STATUS_BUSY	  BIT(0)
#define DMAC_STATUS_STOPPED	  BIT(1)
#define DMAC_STATUS_READ_ERROR	  BIT(16)
#define DMAC_STATUS_WRITE_ERROR	  BIT(17)
#define DMAC_STATUS_CONFIG_ERROR  BIT(18)
#define DMAC_STATUS_TAG_ERROR	  BIT(19)
#define DMAC_STATUS_LENGTH_ERROR  BIT(20) /* A length of 0 */
/* The device took its request away before the block was moved. The transfer ends there */
#define DMAC_STATUS_REQUEST_ERROR BIT(21)

/* Write 1 to clear */
#define DMAC_INTERRUPT_DONE  BIT(0)
#define DMAC_INTERRUPT_ERROR BIT(1) /* Also without COMMAND_INTERRUPT */

/*
 * Behind the channels. ACCESS is secure, which channels the normal world can use. The
 * first bus error, see bus.h.
 */
#define DMAC_REG_ACCESS(n)		     (0x100 + 4 * (n))
#define DMAC_REG_BUS_ERROR_ADDRESS	     0x110
#define DMAC_REG_BUS_ERROR_ATTRIBUTE	     0x114
#define DMAC_REG_SECURE_BUS_ERROR_ADDRESS    0x118
#define DMAC_REG_SECURE_BUS_ERROR_ATTRIBUTE  0x11C
/* The same words of controller 4 */
#define DMAC4_REG_ACCESS(n)		     (0x800 + 4 * (n))
#define DMAC4_REG_BUS_ERROR_ADDRESS	     0x810
#define DMAC4_REG_BUS_ERROR_ATTRIBUTE	     0x814
#define DMAC4_REG_SECURE_BUS_ERROR_ADDRESS   0x818
#define DMAC4_REG_SECURE_BUS_ERROR_ATTRIBUTE 0x81C
/* One interrupt for four channels, group 0 has the channels 0 to 3 */
#define DMAC4_REG_INTERRUPT_STATE(group)     (0x900 + 8 * (group))
#define DMAC4_REG_INTERRUPT_MASK(group) (0x904 + 8 * (group)) /* Bits 3:0 */
#define DMAC4_REG_SECURE_INTERRUPT_STATE(group) (0x920 + 8 * (group))
#define DMAC4_REG_SECURE_INTERRUPT_MASK(group)	(0x924 + 8 * (group))

/* The keys of DMAC5, 32 slots of 256 bits. Secure */
#define DMAC5_KEY_RING_BASE	  ((void *)0xE04E0000)
#define DMAC5_KEY_RING_SLOT(n)	  (0x20 * (n))
#define DMAC5_KEY_RING_REG_ACCESS 0x400 /* Bit n: slot n for the normal world */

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
