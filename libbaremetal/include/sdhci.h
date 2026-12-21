/* SPDX-License-Identifier: MIT */
#ifndef SDHCI_H
#define SDHCI_H

#include "utils.h"

/*
 * SD host controller registers, offsets and bits as in the SD Host
 * Controller Simplified Specification, section 2
 */

#define SDHCI_BLOCK_SIZE 0x04
/* SDMA buffer boundary in bits 12 to 14, transfer block size in 0 to 11 */
#define SDHCI_MAKE_BLKSZ(boundary, size) \
	((((boundary) & 0x7) << 12) | ((size) & 0xFFF))
/* 512 KiB, the largest SDMA buffer boundary */
#define SDHCI_DEFAULT_BOUNDARY_ARG 7

#define SDHCI_BLOCK_COUNT 0x06

#define SDHCI_ARGUMENT 0x08

#define SDHCI_TRANSFER_MODE   0x0C
#define SDHCI_TRNS_DMA	      BIT(0)
#define SDHCI_TRNS_BLK_CNT_EN BIT(1)
#define SDHCI_TRNS_READ	      BIT(4)
#define SDHCI_TRNS_MULTI      BIT(5)

#define SDHCI_COMMAND 0x0E
/* Command index in bits 8 to 13, the flags below in 0 to 7 */
#define SDHCI_MAKE_CMD(index, flags) \
	((((index) & 0xFF) << 8) | ((flags) & 0xFF))
#define SDHCI_CMD_RESP_NONE	  0x00
#define SDHCI_CMD_RESP_LONG	  0x01
#define SDHCI_CMD_RESP_SHORT	  0x02
#define SDHCI_CMD_RESP_SHORT_BUSY 0x03
#define SDHCI_CMD_CRC		  BIT(3)
#define SDHCI_CMD_INDEX		  BIT(4)
#define SDHCI_CMD_DATA		  BIT(5)

#define SDHCI_RESPONSE 0x10

/* The 32 bit data port of the FIFO */
#define SDHCI_BUFFER 0x20

#define SDHCI_PRESENT_STATE	    0x24
#define SDHCI_CMD_INHIBIT	    BIT(0)
#define SDHCI_DATA_INHIBIT	    BIT(1)
#define SDHCI_SPACE_AVAILABLE	    BIT(10)
#define SDHCI_DATA_AVAILABLE	    BIT(11)
#define SDHCI_CARD_PRESENT	    BIT(16)
#define SDHCI_CARD_STATE_STABLE	    BIT(17)
#define SDHCI_CARD_DETECT_PIN_LEVEL BIT(18)

#define SDHCI_HOST_CONTROL    0x28
#define SDHCI_CTRL_4BITBUS    BIT(1)
#define SDHCI_CTRL_HISPD      BIT(2)
#define SDHCI_CTRL_8BITBUS    BIT(5)
/* The card detect follows CDTEST_INS instead of the pin, section 2.2.11 */
#define SDHCI_CTRL_CDTEST_INS BIT(6)
#define SDHCI_CTRL_CDTEST_EN  BIT(7)
/* DMA select in bits 3 and 4 */
#define SDHCI_CTRL_DMA_MASK   (3 << 3)
#define SDHCI_CTRL_ADMA32     (2 << 3)

#define SDHCI_POWER_CONTROL 0x29
#define SDHCI_POWER_ON	    BIT(0)
/* SD bus voltage select in bits 1 to 3 */
#define SDHCI_POWER_180	    (5 << 1)
#define SDHCI_POWER_300	    (6 << 1)
#define SDHCI_POWER_330	    (7 << 1)

#define SDHCI_CLOCK_CONTROL    0x2C
#define SDHCI_CLOCK_INT_EN     BIT(0)
#define SDHCI_CLOCK_INT_STABLE BIT(1)
#define SDHCI_CLOCK_CARD_EN    BIT(2)
/* The 10 bit divider: low 8 bits in 8 to 15, the upper 2 in 6 and 7 */
#define SDHCI_DIVIDER_SHIFT    8
#define SDHCI_DIVIDER_HI_SHIFT 6
#define SDHCI_DIV_MASK	       0xFF
#define SDHCI_DIV_MASK_LEN     8
#define SDHCI_DIV_HI_MASK      0x300

#define SDHCI_TIMEOUT_CONTROL 0x2E
/* The longest data timeout, TMCLK times 2 to the 27 */
#define SDHCI_TIMEOUT_MAX     0xE

#define SDHCI_SOFTWARE_RESET 0x2F
#define SDHCI_RESET_ALL	     BIT(0)
#define SDHCI_RESET_CMD	     BIT(1)
#define SDHCI_RESET_DATA     BIT(2)

/*
 * The normal (bits 0 to 15) and error (16 to 31) interrupt registers, read
 * and written as one word
 */
#define SDHCI_INT_STATUS       0x30
#define SDHCI_INT_ENABLE       0x34
#define SDHCI_SIGNAL_ENABLE    0x38
#define SDHCI_INT_RESPONSE     BIT(0)
#define SDHCI_INT_DATA_END     BIT(1)
#define SDHCI_INT_DMA_END      BIT(3)
#define SDHCI_INT_SPACE_AVAIL  BIT(4)
#define SDHCI_INT_DATA_AVAIL   BIT(5)
#define SDHCI_INT_CARD_INSERT  BIT(6)
#define SDHCI_INT_CARD_REMOVE  BIT(7)
#define SDHCI_INT_CARD_INT     BIT(8)
#define SDHCI_INT_ERROR	       BIT(15)
#define SDHCI_INT_TIMEOUT      BIT(16)
#define SDHCI_INT_CRC	       BIT(17)
#define SDHCI_INT_END_BIT      BIT(18)
#define SDHCI_INT_INDEX	       BIT(19)
#define SDHCI_INT_DATA_TIMEOUT BIT(20)
#define SDHCI_INT_DATA_CRC     BIT(21)
#define SDHCI_INT_DATA_END_BIT BIT(22)
#define SDHCI_INT_ACMD12ERR    BIT(24)
#define SDHCI_INT_ADMA_ERROR   BIT(25)
#define SDHCI_INT_ALL_MASK     0xFFFFFFFFU
/* The errors that leave the command or the data line to be reset */
#define SDHCI_INT_CMD_ERRORS                                     \
	(SDHCI_INT_TIMEOUT | SDHCI_INT_CRC | SDHCI_INT_END_BIT | \
	 SDHCI_INT_INDEX)
#define SDHCI_INT_DATA_ERRORS \
	(SDHCI_INT_DATA_TIMEOUT | SDHCI_INT_DATA_CRC | SDHCI_INT_DATA_END_BIT)

/* ADMA error status, and the address of the 32 bit descriptor table */
#define SDHCI_ADMA_ERROR   0x54
#define SDHCI_ADMA_ADDRESS 0x58

/* ADMA2 descriptor attributes */
#define SDHCI_ADMA2_VALID BIT(0)
#define SDHCI_ADMA2_END	  BIT(1)
#define SDHCI_ADMA2_TRAN  (2 << 4) /* transfer the data of the line */

/* Most bytes one descriptor moves, a length of 0 means this */
#define SDHCI_ADMA2_MAX_LEN 0x10000
/* 32 bit ADMA2 tables and data addresses are 4 byte aligned */
#define SDHCI_ADMA2_ALIGN   4

/* One 32 bit ADMA2 descriptor */
struct sdhci_adma2_desc {
	uint16_t attr; /* SDHCI_ADMA2_* */
	uint16_t len;  /* Bytes, 0 for SDHCI_ADMA2_MAX_LEN */
	uint32_t addr; /* Physical address of the data */
};
static_assert(sizeof(struct sdhci_adma2_desc) == 8);

#endif
