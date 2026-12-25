/* SPDX-License-Identifier: MIT */
#ifndef SDHCI_H
#define SDHCI_H

#include "utils.h"

/*
 * SD host controller registers, offsets and bits as in the SD Host
 * Controller Simplified Specification, section 2. The names are the ones of Linux
 * drivers/mmc/host/sdhci.h.
 *
 * The four hosts of the SoC follow version 2.00. What came with version 3.00 is not
 * there: Host Control 2, the upper bits of the divider, the preset values and the
 * 64 bit addresses. Every host repeats its registers each 0x100 bytes.
 *
 * It is the Arasan core of version 8.9a, as in the Xilinx Zynq-7000. The names of the
 * bits for SPI and boot, which the specification does not have, are from the open source
 * driver of Xilinx, sdps.
 */

/* Address of an SDMA transfer */
#define SDHCI_DMA_ADDRESS 0x00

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
#define SDHCI_TRNS_AUTO_CMD12 BIT(2) /* Stop a transfer of several blocks */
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

/* 16 bytes, a short response is in the first word */
#define SDHCI_RESPONSE 0x10

/* The 32 bit data port of the FIFO */
#define SDHCI_BUFFER 0x20

#define SDHCI_PRESENT_STATE	    0x24
#define SDHCI_CMD_INHIBIT	    BIT(0)
#define SDHCI_DATA_INHIBIT	    BIT(1)
#define SDHCI_DAT_ACTIVE	    BIT(2)
#define SDHCI_DOING_WRITE	    BIT(8)
#define SDHCI_DOING_READ	    BIT(9)
#define SDHCI_SPACE_AVAILABLE	    BIT(10)
#define SDHCI_DATA_AVAILABLE	    BIT(11)
#define SDHCI_CARD_PRESENT	    BIT(16)
#define SDHCI_CARD_STATE_STABLE	    BIT(17)
#define SDHCI_CARD_DETECT_PIN_LEVEL BIT(18)
#define SDHCI_WRITE_PROTECT	    BIT(19)	    /* 1 is writable */
#define SDHCI_DATA_LVL_MASK	    GENMASK(23, 20) /* Level of DAT3 to DAT0 */
#define SDHCI_CMD_LVL		    BIT(24)
#define SDHCI_DATA_HI_LVL_MASK	    GENMASK(28, 25) /* DAT7 to DAT4 */

#define SDHCI_HOST_CONTROL    0x28
#define SDHCI_CTRL_LED	      BIT(0)
#define SDHCI_CTRL_4BITBUS    BIT(1)
#define SDHCI_CTRL_HISPD      BIT(2)
#define SDHCI_CTRL_8BITBUS    BIT(5)
/* The card detect follows CDTEST_INS instead of the pin, section 2.2.11 */
#define SDHCI_CTRL_CDTEST_INS BIT(6)
#define SDHCI_CTRL_CDTEST_EN  BIT(7)
/* DMA select in bits 3 and 4 */
#define SDHCI_CTRL_DMA_MASK   (3 << 3)
#define SDHCI_CTRL_SDMA	      (0 << 3)
#define SDHCI_CTRL_ADMA32     (2 << 3)

#define SDHCI_POWER_CONTROL 0x29
#define SDHCI_POWER_ON	    BIT(0)
/* SD bus voltage select in bits 1 to 3 */
#define SDHCI_POWER_180	    (5 << 1)
#define SDHCI_POWER_300	    (6 << 1)
#define SDHCI_POWER_330	    (7 << 1)

/* Stop between two blocks and go on again */
#define SDHCI_BLOCK_GAP_CONTROL	  0x2A
#define SDHCI_BLOCK_GAP_STOP	  BIT(0)
#define SDHCI_BLOCK_GAP_CONTINUE  BIT(1)
#define SDHCI_BLOCK_GAP_READ_WAIT BIT(2)
#define SDHCI_BLOCK_GAP_INTERRUPT BIT(3)
#define SDHCI_BLOCK_GAP_SPI	  BIT(4) /* SPI mode, not tried with a card */
/*
 * Read the boot area of an eMMC. BOOT holds the CMD line low from the next command with
 * data on, ALT_BOOT starts at once, for a card that got CMD0 with 0xFFFFFFFA. BOOT_ACK
 * expects the acknowledge of the card. Not tried with a card.
 */
#define SDHCI_BLOCK_GAP_BOOT	  BIT(5)
#define SDHCI_BLOCK_GAP_ALT_BOOT  BIT(6)
#define SDHCI_BLOCK_GAP_BOOT_ACK  BIT(7)

/* Which card events wake the system up */
#define SDHCI_WAKE_UP_CONTROL 0x2B
#define SDHCI_WAKE_ON_INT     BIT(0)
#define SDHCI_WAKE_ON_INSERT  BIT(1)
#define SDHCI_WAKE_ON_REMOVE  BIT(2)

#define SDHCI_CLOCK_CONTROL    0x2C
#define SDHCI_CLOCK_INT_EN     BIT(0)
#define SDHCI_CLOCK_INT_STABLE BIT(1)
#define SDHCI_CLOCK_CARD_EN    BIT(2)
/*
 * The 10 bit divider: low 8 bits in 8 to 15, the upper 2 in 6 and 7. The card clock
 * is the base clock / (2 * divider), or the base clock with 0. These hosts take
 * every divider up to 255, the upper 2 bits always read 0.
 */
#define SDHCI_DIVIDER_SHIFT    8
#define SDHCI_DIVIDER_HI_SHIFT 6
#define SDHCI_DIV_MASK	       0xFF
#define SDHCI_DIV_MASK_LEN     8
#define SDHCI_DIV_HI_MASK      0x300

#define SDHCI_TIMEOUT_CONTROL 0x2E
/*
 * A data timeout of 2^(13 + n) clocks. These hosts count the clock of the card, not
 * the fixed one that the capabilities name. 0xE is the longest one.
 */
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
#define SDHCI_INT_BLK_GAP      BIT(2)
#define SDHCI_INT_DMA_END      BIT(3)
#define SDHCI_INT_SPACE_AVAIL  BIT(4)
#define SDHCI_INT_DATA_AVAIL   BIT(5)
#define SDHCI_INT_CARD_INSERT  BIT(6)
#define SDHCI_INT_CARD_REMOVE  BIT(7)
#define SDHCI_INT_CARD_INT     BIT(8)
#define SDHCI_INT_BOOT_ACK     BIT(9)  /* The card sent the acknowledge */
#define SDHCI_INT_BOOT_END     BIT(10) /* ALT_BOOT was turned off */
#define SDHCI_INT_ERROR	       BIT(15)
#define SDHCI_INT_TIMEOUT      BIT(16)
#define SDHCI_INT_CRC	       BIT(17)
#define SDHCI_INT_END_BIT      BIT(18)
#define SDHCI_INT_INDEX	       BIT(19)
#define SDHCI_INT_DATA_TIMEOUT BIT(20)
#define SDHCI_INT_DATA_CRC     BIT(21)
#define SDHCI_INT_DATA_END_BIT BIT(22)
#define SDHCI_INT_BUS_POWER    BIT(23) /* Current limit */
#define SDHCI_INT_ACMD12ERR    BIT(24)
#define SDHCI_INT_ADMA_ERROR   BIT(25)
#define SDHCI_INT_ALL_MASK     0xFFFFFFFFU
/* The errors that leave the command or the data line to be reset */
#define SDHCI_INT_CMD_ERRORS                                     \
	(SDHCI_INT_TIMEOUT | SDHCI_INT_CRC | SDHCI_INT_END_BIT | \
	 SDHCI_INT_INDEX)
#define SDHCI_INT_DATA_ERRORS \
	(SDHCI_INT_DATA_TIMEOUT | SDHCI_INT_DATA_CRC | SDHCI_INT_DATA_END_BIT)

/* Why an Auto CMD12 failed, 16 bits */
#define SDHCI_AUTO_CMD_STATUS	0x3C
#define SDHCI_AUTO_CMD_NOT_RUN	BIT(0)
#define SDHCI_AUTO_CMD_TIMEOUT	BIT(1)
#define SDHCI_AUTO_CMD_CRC	BIT(2)
#define SDHCI_AUTO_CMD_END_BIT	BIT(3)
#define SDHCI_AUTO_CMD_INDEX	BIT(4)
/* The command after it was not sent */
#define SDHCI_AUTO_CMD_NOT_NEXT BIT(7)

/*
 * What the host can do, read only. All four hosts read 0x6DEF30B0: 48 MHz base and
 * timeout clock, ADMA2, SDMA, high speed, suspend, 3.3 V, 1.8 V, an 8 bit bus and SPI.
 * The block size reads 3, 4096 bytes, which the specification does not have.
 */
#define SDHCI_CAPABILITIES     0x40
#define SDHCI_TIMEOUT_CLK_MASK GENMASK(5, 0)
#define SDHCI_TIMEOUT_CLK_UNIT BIT(7)	       /* MHz, not kHz */
#define SDHCI_CLOCK_BASE_MASK  GENMASK(13, 8)  /* MHz */
#define SDHCI_MAX_BLOCK_MASK   GENMASK(17, 16) /* 512 << n */
#define SDHCI_CAN_DO_8BIT      BIT(18)
#define SDHCI_CAN_DO_ADMA2     BIT(19)
#define SDHCI_CAN_DO_ADMA1     BIT(20)
#define SDHCI_CAN_DO_HISPD     BIT(21)
#define SDHCI_CAN_DO_SDMA      BIT(22)
#define SDHCI_CAN_DO_SUSPEND   BIT(23)
#define SDHCI_CAN_VDD_330      BIT(24)
#define SDHCI_CAN_VDD_300      BIT(25)
#define SDHCI_CAN_VDD_180      BIT(26)
#define SDHCI_CAN_INT_MODE     BIT(27) /* Interrupts between blocks */
#define SDHCI_CAN_64BIT	       BIT(28)
#define SDHCI_CAN_SPI	       BIT(29)
#define SDHCI_CAN_SPI_BLOCKS   BIT(30)

/* Reads 1: 4 mA at 3.3 V, the other voltages are not given */
#define SDHCI_MAX_CURRENT	   0x48
#define SDHCI_MAX_CURRENT_330_MASK GENMASK(7, 0) /* 4 mA each */
#define SDHCI_MAX_CURRENT_300_MASK GENMASK(15, 8)
#define SDHCI_MAX_CURRENT_180_MASK GENMASK(23, 16)

/* Raise an error for a test, 16 bits each, the bits of AUTO_CMD_STATUS */
#define SDHCI_SET_ACMD12_ERROR 0x50
/* And the ones of INT_STATUS from bit 16 on */
#define SDHCI_SET_INT_ERROR    0x52

/* ADMA error status, and the address of the 32 bit descriptor table */
#define SDHCI_ADMA_ERROR	    0x54
/* The descriptor state it stopped in */
#define SDHCI_ADMA_ERROR_STATE_MASK GENMASK(1, 0)
#define SDHCI_ADMA_ERROR_LENGTH	    BIT(2)
#define SDHCI_ADMA_ADDRESS	    0x58

/*
 * The data timeout with BLOCK_GAP_ALT_BOOT in clocks of the card, 32 bits. Version 3 has
 * the preset values here.
 */
#define SDHCI_BOOT_TIMEOUT 0x60

/*
 * 8 bits, likely SPI_INT_SUPPORT of the Zynq-7000: a card in SPI mode can raise its
 * interrupt also without its chip select
 */
#define SDHCI_SPI_INT_SUPPORT 0xF0

/* Which slots have an interrupt, 16 bits */
#define SDHCI_SLOT_INT_STATUS 0xFC

/* Reads 0x8901, 16 bits */
#define SDHCI_HOST_VERSION    0xFE
#define SDHCI_VENDOR_VER_MASK GENMASK(15, 8)
#define SDHCI_SPEC_VER_MASK   GENMASK(7, 0)
#define SDHCI_SPEC_200	      1

/* ADMA2 descriptor attributes */
#define SDHCI_ADMA2_VALID BIT(0)
#define SDHCI_ADMA2_END	  BIT(1)
#define SDHCI_ADMA2_INT	  BIT(2)   /* Raise SDHCI_INT_DMA_END after it */
#define SDHCI_ADMA2_NOP	  (0 << 4) /* go to the next line */
#define SDHCI_ADMA2_TRAN  (2 << 4) /* transfer the data of the line */
#define SDHCI_ADMA2_LINK  (3 << 4) /* go on with the table at addr */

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
