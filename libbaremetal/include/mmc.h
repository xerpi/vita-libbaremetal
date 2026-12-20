/* SPDX-License-Identifier: MIT */
#ifndef MMC_H
#define MMC_H

#include <stdint.h>
#include "utils.h"

/*
 * SD commands and OCR bits, as in the SD Physical Layer Simplified
 * Specification, and the eMMC commands of JEDEC JESD84
 */
#define MMC_CMD_GO_IDLE_STATE		0
#define MMC_CMD_SEND_OP_COND		1
#define MMC_CMD_ALL_SEND_CID		2
#define MMC_CMD_SET_RELATIVE_ADDR	3
#define MMC_CMD_SWITCH			6
#define MMC_CMD_SELECT_CARD		7
#define SD_CMD_SEND_IF_COND		8
#define MMC_CMD_SEND_EXT_CSD		8
#define MMC_CMD_SEND_CSD		9
#define MMC_CMD_STOP_TRANSMISSION	12
#define MMC_CMD_SEND_STATUS		13
#define MMC_CMD_READ_SINGLE_BLOCK	17
#define MMC_CMD_READ_MULTIPLE_BLOCK	18
#define MMC_CMD_SEND_TUNING_BLOCK	19
#define MMC_CMD_SEND_TUNING_BLOCK_HS200 21
#define MMC_CMD_SET_BLOCK_COUNT		23
#define MMC_CMD_WRITE_SINGLE_BLOCK	24
#define MMC_CMD_WRITE_MULTIPLE_BLOCK	25

/* OCR: power up done, and sector instead of byte addressing */
#define MMC_OCR_BUSY	      BIT(31)
#define MMC_OCR_ACCESS_SECTOR BIT(30)

/* OCR voltage window: bit 7 is the low voltage range, bits 15 to 23 */
#define MMC_VDD_165_195 BIT(7)
#define MMC_VDD_27_28	BIT(15)
#define MMC_VDD_28_29	BIT(16)
#define MMC_VDD_29_30	BIT(17)
#define MMC_VDD_30_31	BIT(18)
#define MMC_VDD_31_32	BIT(19)
#define MMC_VDD_32_33	BIT(20)
#define MMC_VDD_33_34	BIT(21)
#define MMC_VDD_34_35	BIT(22)
#define MMC_VDD_35_36	BIT(23)

/* What the host expects back from a command */
#define MMC_RSP_NONE	0
#define MMC_RSP_PRESENT BIT(0)
#define MMC_RSP_136	BIT(1) /* 136 bit response, R2 */
#define MMC_RSP_CRC	BIT(2)
#define MMC_RSP_BUSY	BIT(3)
#define MMC_RSP_OPCODE	BIT(4) /* the response echoes the command index */
#define MMC_RSP_R1	(MMC_RSP_PRESENT | MMC_RSP_CRC | MMC_RSP_OPCODE)
#define MMC_RSP_R1B	(MMC_RSP_R1 | MMC_RSP_BUSY)
#define MMC_RSP_R2	(MMC_RSP_PRESENT | MMC_RSP_136 | MMC_RSP_CRC)
#define MMC_RSP_R3	MMC_RSP_PRESENT
/* R7, the CMD8 response */
#define MMC_RSP_R7	(MMC_RSP_PRESENT | MMC_RSP_CRC | MMC_RSP_OPCODE)

/* The card version the host found: SD flag, major, minor and change */
#define SD_VERSION_SD (1U << 31)
#define SD_VERSION(major, minor, change)             \
	(SD_VERSION_SD | ((uint32_t)(major) << 16) | \
	 ((uint32_t)(minor) << 8) | (uint32_t)(change))
#define SD_VERSION_2 SD_VERSION(2, 0, 0)

struct mmc_cmd {
	uint16_t cmdidx;
	uint32_t resp_type;
	uint32_t cmdarg;
	uint32_t response[4];
};

/* EXT_CSD: its size and the byte offsets of the fields */
#define MMC_EXT_CSD_SIZE      512
#define MMC_EXT_CSD_BUS_WIDTH 183
#define MMC_EXT_CSD_HS_TIMING 185
#define MMC_EXT_CSD_CARD_TYPE 196
#define MMC_EXT_CSD_SEC_CNT   212 /* 4 bytes, little endian */

#define MMC_EXT_CSD_BUS_WIDTH_4	 1
#define MMC_EXT_CSD_BUS_WIDTH_8	 2
#define MMC_EXT_CSD_CARD_TYPE_26 BIT(0) /* High speed at 26 MHz */
#define MMC_EXT_CSD_CARD_TYPE_52 BIT(1) /* High speed at 52 MHz */

/* CMD6 argument that writes value to the EXT_CSD byte at index */
#define MMC_SWITCH_WRITE_BYTE 3
#define MMC_SWITCH_ARG(index, value) \
	((uint32_t)MMC_SWITCH_WRITE_BYTE << 24 | (index) << 16 | (value) << 8)

/* Card status, the R1 response */
#define MMC_STATUS_SWITCH_ERROR	  BIT(7)
#define MMC_STATUS_READY_FOR_DATA BIT(8)
#define MMC_STATUS_STATE(status)  (((status) >> 9) & 0xF)
#define MMC_STATE_TRAN		  4
/* The error bits of the card status, bits 31 to 26, 24 to 13 and 3 */
#define MMC_STATUS_ERRORS	  0xFDFFE008

#define MMC_DATA_READ  1
#define MMC_DATA_WRITE 2

struct mmc_data {
	union {
		void *dest;	 /* MMC_DATA_READ */
		const void *src; /* MMC_DATA_WRITE */
	};
	uint32_t flags;
	uint32_t blocks;
	uint32_t blocksize;
};

#endif
