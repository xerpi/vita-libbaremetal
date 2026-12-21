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
#define SD_CMD_SWITCH_FUNC		6
#define MMC_CMD_SELECT_CARD		7
#define SD_CMD_SEND_IF_COND		8
#define MMC_CMD_SEND_EXT_CSD		8
#define MMC_CMD_SEND_CSD		9
#define MMC_CMD_STOP_TRANSMISSION	12
#define MMC_CMD_SEND_STATUS		13
#define MMC_CMD_SET_BLOCKLEN		16
#define MMC_CMD_READ_SINGLE_BLOCK	17
#define MMC_CMD_READ_MULTIPLE_BLOCK	18
#define MMC_CMD_SEND_TUNING_BLOCK	19
#define MMC_CMD_SEND_TUNING_BLOCK_HS200 21
#define MMC_CMD_SET_BLOCK_COUNT		23
#define MMC_CMD_WRITE_SINGLE_BLOCK	24
#define MMC_CMD_WRITE_MULTIPLE_BLOCK	25
#define SD_CMD_APP_CMD			55

/* SD application commands, each sent after SD_CMD_APP_CMD */
#define SD_CMD_APP_SET_BUS_WIDTH 6
#define SD_CMD_APP_SEND_OP_COND	 41
#define SD_CMD_APP_SEND_SCR	 51

/* ACMD6 argument for the 4 bit bus */
#define SD_BUS_WIDTH_4 2

/* R1 card status bit: the card takes the next command as an ACMD */
#define SD_STATUS_APP_CMD BIT(5)

/* OCR: power up done, and sector instead of byte addressing */
#define MMC_OCR_BUSY	      BIT(31)
#define MMC_OCR_ACCESS_SECTOR BIT(30)
/* The same bit on an SD card: high capacity, addressed in sectors */
#define SD_OCR_CCS	      MMC_OCR_ACCESS_SECTOR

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
/* R4, the CMD5 response, with no CRC or index like R3 */
#define MMC_RSP_R4	MMC_RSP_PRESENT
/* R5, the CMD52 response, and R6, the SD CMD3 response with the address */
#define MMC_RSP_R5	(MMC_RSP_PRESENT | MMC_RSP_CRC | MMC_RSP_OPCODE)
#define MMC_RSP_R6	(MMC_RSP_PRESENT | MMC_RSP_CRC | MMC_RSP_OPCODE)
/* R7, the CMD8 response */
#define MMC_RSP_R7	(MMC_RSP_PRESENT | MMC_RSP_CRC | MMC_RSP_OPCODE)

/* The card version the host found: SD flag, major, minor and change */
#define SD_VERSION_SD (1U << 31)
#define SD_VERSION(major, minor, change)             \
	(SD_VERSION_SD | ((uint32_t)(major) << 16) | \
	 ((uint32_t)(minor) << 8) | (uint32_t)(change))
#define SD_VERSION_1 SD_VERSION(1, 0, 0)
#define SD_VERSION_2 SD_VERSION(2, 0, 0)

/*
 * SD CSD fields as the bit they start at and their width, and the
 * structure versions: 1 for standard capacity, 2 for high and extended
 */
#define SD_CSD_STRUCTURE    126, 2
#define SD_CSD_CCC	    84, 12
#define SD_CSD_READ_BL_LEN  80, 4
#define SD_CSD_C_SIZE_V1    62, 12
#define SD_CSD_C_SIZE_MULT  47, 3
#define SD_CSD_C_SIZE_V2    48, 22
#define SD_CSD_STRUCTURE_V1 0
#define SD_CSD_STRUCTURE_V2 1

/*
 * CID fields the same way: manufacturer, OEM, product name, revision,
 * serial number and manufacturing date. SD and MMC lay them out apart.
 */
#define SD_CID_MID  120, 8
#define SD_CID_OID  104, 16
#define SD_CID_PNM  64, 40
#define SD_CID_PRV  56, 8
#define SD_CID_PSN  24, 32
#define SD_CID_MDT  8, 12
#define MMC_CID_MID 120, 8
#define MMC_CID_OID 104, 8
#define MMC_CID_PNM 56, 48
#define MMC_CID_PRV 48, 8
#define MMC_CID_PSN 16, 32
#define MMC_CID_MDT 8, 8

/*
 * SCR, 8 bytes in the order the card sends them: the spec version, the bus
 * widths and the commands the card supports
 */
#define SD_SCR_SIZE		8
#define SD_SCR_SPEC(scr)	((scr)[0] & 0xF)
#define SD_SCR_BUS_WIDTH_4(scr) ((scr)[1] & BIT(2))
#define SD_SCR_SPEC3(scr)	((scr)[2] & BIT(7))
#define SD_SCR_SPEC4(scr)	((scr)[2] & BIT(2))
#define SD_SCR_SPECX(scr)	(((scr)[2] & 3) << 2 | (scr)[3] >> 6)
#define SD_SCR_CMD23(scr)	((scr)[3] & BIT(1))

/* The CSD command class of SD_CMD_SWITCH_FUNC */
#define SD_CCC_SWITCH BIT(10)

/*
 * SD_CMD_SWITCH_FUNC argument: check or set a function of group 1, the
 * access mode, and keep the other groups. The card answers with a 64 byte
 * status that holds the group 1 functions it supports and the one it chose.
 */
#define SD_SWITCH_CHECK 0
#define SD_SWITCH_SET	1
#define SD_SWITCH_ARG(mode, value) \
	((uint32_t)(mode) << 31 | 0x00FFFFF0 | (uint32_t)(value))
#define SD_SWITCH_HIGH_SPEED	  1
#define SD_SWITCH_STATUS_SIZE	  64
#define SD_SWITCH_GROUP1_SUPPORT  13
#define SD_SWITCH_GROUP1_SELECTED 16

/* EXT_CSD: its size and the byte offsets of the fields */
#define MMC_EXT_CSD_SIZE      512
#define MMC_EXT_CSD_BUS_WIDTH 183
#define MMC_EXT_CSD_HS_TIMING 185
#define MMC_EXT_CSD_REV	      192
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

/* SDIO commands, registers and CIS, as in the SDIO Simplified Specification */
#define SD_IO_SEND_OP_COND 5
#define SD_IO_RW_DIRECT	   52

/* CMD5 response: power up done, function count, voltage window */
#define SDIO_OCR_READY		BIT(31)
#define SDIO_OCR_FUNCTIONS(ocr) (((ocr) >> 28) & 7)
#define SDIO_OCR_VOLTAGES	0x00FFFFFF

/* CMD52 argument, a write when write is set, and its limits */
#define SDIO_RW_DIRECT_ARG(write, function, addr, data)         \
	((uint32_t)(write) << 31 | (uint32_t)(function) << 28 | \
	 (uint32_t)(addr) << 9 | (uint32_t)(data))
#define SDIO_MAX_FUNCTION 7
#define SDIO_MAX_ADDRESS  0x1FFFF

/* R5: the error flags and the data byte */
#define SDIO_R5_COM_CRC_ERROR	BIT(15)
#define SDIO_R5_ILLEGAL_COMMAND BIT(14)
#define SDIO_R5_ERROR		BIT(11)
#define SDIO_R5_FUNCTION_NUMBER BIT(9)
#define SDIO_R5_OUT_OF_RANGE	BIT(8)
#define SDIO_R5_ERRORS                                                     \
	(SDIO_R5_COM_CRC_ERROR | SDIO_R5_ILLEGAL_COMMAND | SDIO_R5_ERROR | \
	 SDIO_R5_FUNCTION_NUMBER | SDIO_R5_OUT_OF_RANGE)
#define SDIO_R5_DATA(response) ((response) & 0xFF)

/* CCCR, the card common registers in function 0 */
#define SDIO_CCCR_IF	    0x07
#define SDIO_BUS_WIDTH_MASK 0x03
#define SDIO_BUS_WIDTH_4BIT 0x02
#define SDIO_CCCR_CAPS	    0x08
#define SDIO_CCCR_CAP_LSC   BIT(6) /* Low speed card, up to 400 kHz */
#define SDIO_CCCR_CAP_4BLS  BIT(7) /* And it has the 4 bit bus */
#define SDIO_CCCR_CIS	    0x09   /* 3 bytes, little endian */
#define SDIO_CCCR_SPEED	    0x13
#define SDIO_SPEED_SHS	    BIT(0) /* High speed supported */
#define SDIO_SPEED_EHS	    BIT(1) /* High speed enabled */

/* CIS tuples: a code, the size of the body, the body */
#define SDIO_CISTPL_NULL   0x00 /* No size byte */
#define SDIO_CISTPL_MANFID 0x20 /* Manufacturer and card ids, 2 bytes each */
#define SDIO_CISTPL_END	   0xFF

struct mmc_cmd {
	uint16_t cmdidx;
	uint32_t resp_type;
	uint32_t cmdarg;
	uint32_t response[4];
};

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
