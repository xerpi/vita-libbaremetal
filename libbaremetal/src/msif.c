/* SPDX-License-Identifier: MIT */
/*
 * For more information about the memory card authentication check
 * https://github.com/motoharu-gosuto/psvcmd56
 *
 * The sequencer programs are the ones dejavu loads
 * https://github.com/TheOfficialFloW/dejavu
 *
 * TPC codes and card registers are named as in Linux
 * include/linux/memstick.h, host status bits as in
 * drivers/memstick/host/tifm_ms.c
 */

#include <string.h>
#include "msif.h"
#include "board.h"
#include "pervasive.h"
#include "syscon.h"
#include "timer.h"
#include "utils.h"
#include "aes.h"
#include "des.h"

#define MSIF_BASE ((void *)0xE0900000)

/*
 * The registers have 16 bits if nothing else is said. A read of 32 bits gives the
 * one with the lower address in the upper half.
 *
 * Sequencer, a small 16 bit processor that runs whole card commands. It has four
 * registers R0 to R3, a flag for the last compare and its own memory for 256
 * instructions.
 */
#define MSIF_REG_SEQ_CONTROL	  0x00
#define MSIF_REG_SEQ_ADDRESS	  0x02 /* Where to load or start a program */
#define MSIF_REG_SEQ_RESET	  0x04
#define MSIF_REG_SEQ_RESULT	  0x08
/* 32 bits. A wait for the card ends too early with bit 18 set, others unknown */
#define MSIF_REG_SEQ_CONFIG	  0x0C
#define MSIF_REG_SEQ_R(n)	  (0x10 + 2 * (n))
/* What the programs here use the registers for */
#define MSIF_REG_SEQ_SECTOR_COUNT MSIF_REG_SEQ_R(0)
#define MSIF_REG_SEQ_CODE	  MSIF_REG_SEQ_R(3) /* 0 is no error */
/* 0x18 and 0x1A take any value, purpose unknown */
#define MSIF_REG_SEQ_PROGRAM	  0x20 /* Takes one instruction per write */
/*
 * 8 bits, a queue for commands and other short data. It goes to the card or comes
 * from it, see MSIF_SEQ_CONTROL_COMMAND_OUT
 */
#define MSIF_REG_SEQ_COMMAND	  0x24
/*
 * 32 bits, bytes the program has put out. A read takes them away, it gives all
 * ones when there are none.
 */
#define MSIF_REG_SEQ_OUTPUT	  0x28

/*
 * DMA channels, 32 bits. The first one moves bytes of the card from the queue of
 * MSIF_REG_SEQ_COMMAND to memory, it does not fill that queue. The sector data
 * goes through the second one, both ways
 */
#define MSIF_REG_DMA_ADDRESS(ch) (0x80 + (ch) * 0x10)
#define MSIF_REG_DMA_NEXT(ch)	 (0x84 + (ch) * 0x10)
#define MSIF_REG_DMA_CONTROL(ch) (0x88 + (ch) * 0x10)
#define MSIF_DMA_CHANNEL_SECTORS 1

/* Transfer engine, one TPC at a time through the FIFO */
#define MSIF_REG_COMMAND    0x30
#define MSIF_REG_DATA	    0x34 /* 32 bits */
#define MSIF_REG_STATUS	    0x38
#define MSIF_REG_SYSTEM	    0x3C
#define MSIF_REG_FIFO	    0x40 /* 16 bits, like the next four. MSIF_FIFO_* */
#define MSIF_REG_FIFO_EVENT 0x44 /* MSIF_FIFO_EVENT_* */
#define MSIF_REG_UNK_48	    0x48 /* Read only, always 0x1100 */
/* Bit n: TPC n raises MSIF_STATUS_FIFO_RW only once, whatever FIFO_EVENT says */
#define MSIF_REG_FIFO_EVENT_ONCE 0x4C
/* 0x209E after a reset, all bits can be written, no effect found */
#define MSIF_REG_UNK_7C		 0x7C
#define MSIF_REG_CONFIG		 0xA0 /* 32 bits, differs between the models */

/* Take the data lines one card clock later. At the normal speeds all data is wrong then */
#define MSIF_FIFO_SAMPLE_LATE BIT(0)
#define MSIF_FIFO_FULL	      BIT(4)	  /* Read only */
#define MSIF_FIFO_EMPTY	      BIT(5)	  /* Read only */
#define MSIF_FIFO_UNK_15_8 GENMASK(15, 8) /* 2 after a reset, no effect found */

/*
 * After how many words of a TPC through DATA the next MSIF_STATUS_FIFO_RW comes. Not for
 * the sequencer with DMA.
 */
#define MSIF_FIFO_EVENT_INTERVAL_MASK GENMASK(1, 0)
#define MSIF_FIFO_EVENT_1_WORD	      0
#define MSIF_FIFO_EVENT_2_WORDS	      1 /* After a reset */
#define MSIF_FIFO_EVENT_4_WORDS	      2
#define MSIF_FIFO_EVENT_ONCE   3       /* Only the first, then see FIFO_EMPTY */
#define MSIF_FIFO_EVENT_WRITE  BIT(8)  /* The last TPC sent data to the card */
#define MSIF_FIFO_EVENT_UNK_10 BIT(10) /* Can be written, no effect found */

#define MSIF_COMMAND_TPC_SHIFT 12
#define MSIF_COMMAND_SIZE_MASK 0x7FF

#define MSIF_SEQ_CONTROL_START	     0x0001
#define MSIF_SEQ_CONTROL_DONE	     0x0004
#define MSIF_SEQ_CONTROL_DONE_ACK    0x0008
/* The sector data goes to the card, else it comes from it */
#define MSIF_SEQ_CONTROL_DATA_OUT    0x0010
/* The same for the bytes of MSIF_REG_SEQ_COMMAND */
#define MSIF_SEQ_CONTROL_COMMAND_OUT 0x0080
#define MSIF_SEQ_CONTROL_UNK_65	     0x0060 /* A read works with any value */
#define MSIF_SEQ_CONTROL_READ \
	(MSIF_SEQ_CONTROL_COMMAND_OUT | MSIF_SEQ_CONTROL_UNK_65)
#define MSIF_SEQ_CONTROL_WRITE \
	(MSIF_SEQ_CONTROL_COMMAND_OUT | MSIF_SEQ_CONTROL_DATA_OUT)
#define MSIF_SEQ_CONTROL_INIT MSIF_SEQ_CONTROL_UNK_65

/* The low byte of MSIF_REG_SEQ_ADDRESS is where the program stopped */
#define MSIF_SEQ_ADDRESS_PC_MASK  0x00FF
/* After the wait at address 1, the reason is in MSIF_REG_SEQ_CODE */
#define MSIF_SEQ_ADDRESS_PC_ERROR 0x02

#define MSIF_SEQ_RESET_START 0x0001
#define MSIF_SEQ_RESET_UNK2  0x0004

#define MSIF_SEQ_RESULT_CODE_MASK 0x000F /* From MSIF_SEQ_HALT, 0 is success */
#define MSIF_SEQ_RESULT_STOPPED	  0x0020 /* A wait or a TPC ran out of time */
#define MSIF_SEQ_RESULT_ENDED	  0x0040 /* Reached a halt, see the code */
/* A transfer error. ENDED is not set with it after MSIF_SEQ_TPC_STOP_ERROR */
#define MSIF_SEQ_RESULT_ERROR	  0x0080
/* Bytes from the card in MSIF_REG_SEQ_COMMAND */
#define MSIF_SEQ_RESULT_COMMAND	  0x0100
#define MSIF_SEQ_RESULT_OUTPUT	  0x0200 /* Bytes in MSIF_REG_SEQ_OUTPUT */
#define MSIF_SEQ_RESULT_EQUAL	  0x1000 /* The last compare was equal */
#define MSIF_SEQ_RESULT_UNK_14	  0x4000 /* Always 1, also after a reset */

#define MSIF_SEQ_CONFIG_UNK_MASK 0x00300000 /* Cleared for sector transfers */

#define MSIF_SEQ_TIMEOUT_US	   20000000
#define MSIF_SEQ_CANCEL_TIMEOUT_US 1000000

/*
 * SoC revision 0: the signals to the card are late. From 54 MHz on the card takes no
 * commands then, from 65 MHz on it does again and answers one clock later. All other bits
 * of CONFIG but INPUT can be written there, no effect found.
 */
#define MSIF_CONFIG_OUTPUT_LATE	 BIT(0)
/*
 * SoC revision 0: DIRECT takes a shorter way for the data from the card, all of it is one
 * card clock early then and wrong. All other values are the same.
 */
#define MSIF_CONFIG_INPUT_MASK	 GENMASK(14, 8)
#define MSIF_CONFIG_INPUT_DIRECT (7 << 8)
/* Config bits that stay as they are, on SoC revision 0 and 1 */
#define MSIF_CONFIG_KEEP_REV0	 0xFFFF80FF
#define MSIF_CONFIG_KEEP_REV1	 0xFF00FFF0

/* Card power off and settle times for the power cycle in msif_setup() */
#define MSIF_POWER_OFF_MS 10
#define MSIF_POWER_ON_MS  10

/* The AES-128 key pair the card keys come from, and its generation */
#define MSIF_MASTER_KEY_SIZE	   32
#define MSIF_MASTER_KEY_GENERATION 0
/* How long a new card has to stay, like the SD slots */
#define MSIF_DETECT_DEBOUNCE_MS	   200

/*
 * Sequencer instructions. The high byte is the operation, in most of them its low
 * two bits are the number of a register. More words can follow.
 */

/* Times in the low 4 bits, all 8 % longer than given here. More from 11 up */
#define MSIF_SEQ_TIME_1_MS    1
#define MSIF_SEQ_TIME_4_MS    2
#define MSIF_SEQ_TIME_5_MS    3
#define MSIF_SEQ_TIME_7_5_MS  4
#define MSIF_SEQ_TIME_10_MS   5
#define MSIF_SEQ_TIME_75_MS   6
#define MSIF_SEQ_TIME_100_MS  7
#define MSIF_SEQ_TIME_750_MS  8
#define MSIF_SEQ_TIME_1000_MS 9
#define MSIF_SEQ_TIME_1125_MS 10
#define MSIF_SEQ_TIME_LONG    11

#define MSIF_SEQ_HALT(code)  (code) /* Code 0 is a normal end */
#define MSIF_SEQ_DELAY(time) (0x0200 | (time))
/* Wait until the card raises INT. The program stops when the time is over */
#define MSIF_SEQ_WAIT(time)  (0x0300 | (time))
/* Words of the form 0xE000 do nothing that is known, one is in the init program */
#define MSIF_SEQ_NOP	     0xE000

/*
 * Operands, the low byte of the instructions below. From 0x80 on it is a register
 * of this page, MSIF_REG_XXX, the high byte of the data first. A compare puts it
 * in Rn too.
 */
#define MSIF_SEQ_OPERAND_RN	  0x00 /* Rn itself */
#define MSIF_SEQ_OPERAND_RN_UP	  0x40 /* Rn after adding 1, 0x50 adds 4 */
#define MSIF_SEQ_OPERAND_RN_DOWN  0x60 /* Rn after taking 1, 0x70 takes 4 */
#define MSIF_SEQ_OPERAND_BUS(reg) (0x80 | (reg))

/* Rn = value */
#define MSIF_SEQ_LOAD(n, value)		     (0x4400 | (n) << 8), (value)
/* operand = Rn */
#define MSIF_SEQ_STORE(n, operand)	     (0x6000 | (n) << 8 | (operand))
/* operand = value */
#define MSIF_SEQ_STORE_VALUE(operand, value) (0x6400 | (operand)), (value)
/* Compare with value */
#define MSIF_SEQ_COMPARE(n, operand, value) \
	(0x8400 | (n) << 8 | (operand)), (value)
/* Compare with value, without the bits that are set in mask */
#define MSIF_SEQ_COMPARE_MASKED(n, operand, value, mask) \
	(0x8800 | (n) << 8 | (operand)), (uint16_t)(value), (uint16_t)(mask)

/*
 * Branches on the last compare. The offset counts words from the branch itself, so
 * it is written as target minus here.
 */
#define MSIF_SEQ_BEQ(offset) (0xA080 | ((offset) & 0x7F))
#define MSIF_SEQ_BNE(offset) (0xA180 | ((offset) & 0x7F))
#define MSIF_SEQ_B(offset)   (0xA280 | ((offset) & 0x7F))

/* The forms the programs use. The sector count is in R0, the code in R3 */
#define MSIF_SEQ_SET_COUNT(n)	MSIF_SEQ_LOAD(0, n)
#define MSIF_SEQ_COUNT_DOWN()	MSIF_SEQ_COMPARE(0, MSIF_SEQ_OPERAND_RN_DOWN, 0)
#define MSIF_SEQ_SET_CODE(code) MSIF_SEQ_LOAD(3, code)
#define MSIF_SEQ_PUT_OUTPUT(value) \
	MSIF_SEQ_LOAD(2, value),   \
		MSIF_SEQ_STORE(2,  \
			       MSIF_SEQ_OPERAND_BUS(MSIF_REG_SEQ_OUTPUT + 1))
#define MSIF_SEQ_TEST(operand, value, mask) \
	MSIF_SEQ_COMPARE_MASKED(1, operand, value, mask)
/* Equal when none of the bits are set */
#define MSIF_SEQ_TEST_NONE(operand, bits) \
	MSIF_SEQ_TEST(operand, ~(bits), ~(bits))
/* Equal when the bits read value */
#define MSIF_SEQ_TEST_BITS(operand, bits, value) \
	MSIF_SEQ_TEST(operand, value, ~(bits))
/* Equal when all of the bits of the first byte are set, in R2 */
#define MSIF_SEQ_TEST_HIGH_ALL(operand, bits) \
	MSIF_SEQ_COMPARE_MASKED(2, operand, (bits) << 8, ~((bits) << 8))

/* What the programs compare */
#define MSIF_SEQ_LAST	    MSIF_SEQ_OPERAND_RN /* The value of the last test */
/* INT register in the parallel modes, the low byte of the status */
#define MSIF_SEQ_INT	    MSIF_SEQ_OPERAND_BUS(MSIF_REG_STATUS)
/* INT from MSIF_SEQ_READ_INT, in the high byte */
#define MSIF_SEQ_INT_SERIAL MSIF_SEQ_OPERAND_BUS(MSIF_REG_DATA)

/*
 * Run a TPC and wait for its end. The low 4 bits are the time limit, the program
 * stops after it. The second word is as in MSIF_REG_COMMAND. Bits 4 and 6 have no
 * effect.
 */
#define MSIF_SEQ_RUN_TPC	  0x2000
/* Words that follow, the TPC and the data in the program. 0 works like 5 */
#define MSIF_SEQ_TPC_WORDS_MASK	  GENMASK(12, 10)
#define MSIF_SEQ_TPC_WORDS(n)	  FIELD_PREP(MSIF_SEQ_TPC_WORDS_MASK, n)
/*
 * Where the data is: in the program, in MSIF_REG_DATA, in the queue of
 * MSIF_REG_SEQ_COMMAND or in the one for sectors (DMA channel 1). The queue of
 * MSIF_REG_SEQ_COMMAND works with 1 and 5 too, and received data gets there with 2
 * and 3. With 4 the time runs out.
 */
#define MSIF_SEQ_TPC_DATA_MASK	  GENMASK(9, 7)
#define MSIF_SEQ_TPC_DATA(n)	  FIELD_PREP(MSIF_SEQ_TPC_DATA_MASK, n)
#define MSIF_SEQ_TPC_DATA_INLINE  MSIF_SEQ_TPC_DATA(0)
#define MSIF_SEQ_TPC_DATA_FIFO	  MSIF_SEQ_TPC_DATA(1)
#define MSIF_SEQ_TPC_DATA_COMMAND MSIF_SEQ_TPC_DATA(6)
#define MSIF_SEQ_TPC_DATA_SECTOR  MSIF_SEQ_TPC_DATA(7)
/* Stop the program after a transfer error, else it goes on */
#define MSIF_SEQ_TPC_STOP_ERROR	  BIT(5)

#define MSIF_SEQ_TPC(tpc, size) (((tpc) << MSIF_COMMAND_TPC_SHIFT) | (size))
/*
 * In the second word: the data goes through the queues of the sequencer. Without
 * it received data stays in MSIF_REG_DATA
 */
#define MSIF_SEQ_TPC_QUEUE	0x0800

#define MSIF_SEQ_SEND_COMMAND(tpc, size)                       \
	(MSIF_SEQ_RUN_TPC | MSIF_SEQ_TPC_WORDS(1) |            \
	 MSIF_SEQ_TPC_DATA_COMMAND | MSIF_SEQ_TPC_STOP_ERROR | \
	 MSIF_SEQ_TIME_1_MS),                                  \
		(MSIF_SEQ_TPC_QUEUE | MSIF_SEQ_TPC(tpc, size))
#define MSIF_SEQ_DMA(tpc, size, time)                                          \
	(MSIF_SEQ_RUN_TPC | MSIF_SEQ_TPC_WORDS(1) | MSIF_SEQ_TPC_DATA_SECTOR | \
	 MSIF_SEQ_TPC_STOP_ERROR | (time)),                                    \
		(MSIF_SEQ_TPC_QUEUE | MSIF_SEQ_TPC(tpc, size))
#define MSIF_SEQ_DMA_READ(tpc, size) MSIF_SEQ_DMA(tpc, size, MSIF_SEQ_TIME_4_MS)
#define MSIF_SEQ_DMA_WRITE(tpc, size) \
	MSIF_SEQ_DMA(tpc, size, MSIF_SEQ_TIME_7_5_MS)
/* The received byte stays in MSIF_REG_DATA */
#define MSIF_SEQ_READ_INT(tpc, size)                                         \
	(MSIF_SEQ_RUN_TPC | MSIF_SEQ_TPC_WORDS(1) | MSIF_SEQ_TPC_DATA_FIFO | \
	 MSIF_SEQ_TPC_STOP_ERROR | MSIF_SEQ_TIME_1_MS),                      \
		MSIF_SEQ_TPC(tpc, size)
/* The data is in the four words that follow, high byte first */
#define MSIF_SEQ_SEND_INLINE(tpc, size, d0, d1, d2, d3)                        \
	(MSIF_SEQ_RUN_TPC | MSIF_SEQ_TPC_WORDS(5) | MSIF_SEQ_TPC_DATA_INLINE | \
	 MSIF_SEQ_TPC_STOP_ERROR | MSIF_SEQ_TIME_1_MS),                        \
		MSIF_SEQ_TPC(tpc, size), (d0), (d1), (d2), (d3)

/* The output of the init program, its first byte is 1 for a writable card */
#define MSIF_SEQ_OUTPUT_WRITABLE  0x0100
#define MSIF_SEQ_OUTPUT_READ_ONLY 0x0000

#define MSIF_DMA_CONTROL_LENGTH_MASK GENMASK(15, 0) /* In 32 bit words */
/* Bytes in a burst, the length has to be a multiple of it */
#define MSIF_DMA_CONTROL_BURST_4     (0 << 16)
#define MSIF_DMA_CONTROL_BURST_16    (3 << 16)
#define MSIF_DMA_CONTROL_BURST_32    (5 << 16)
#define MSIF_DMA_CONTROL_BURST_64    (7 << 16)
#define MSIF_DMA_CONTROL_UNK_29	     BIT(29) /* Can be written */
#define MSIF_DMA_CONTROL_NEXT	     BIT(30) /* Another descriptor follows */
#define MSIF_DMA_CONTROL_ENABLE	     BIT(31)

/* Bytes per descriptor, well inside the 16 bit word count */
#define MSIF_DMA_CHUNK_SIZE (MSIF_DMA_DESC_SECTORS * MSIF_SECTOR_SIZE)

/*
 * Write a 1 to clear. With MSIF_SYSTEM_SRAC a read clears TIMEOUT, CRC_ERROR, READY
 * and MSINT too.
 */
#define MSIF_STATUS_INT_MASK \
	0x00FF /* MS_INT_REG_*, parallel modes, with MSINT */
#define MSIF_STATUS_TIMEOUT   0x0100
#define MSIF_STATUS_CRC_ERROR 0x0200
#define MSIF_STATUS_READY     0x1000 /* The TPC is over */
#define MSIF_STATUS_MSINT     0x2000 /* The card raised INT */
#define MSIF_STATUS_FIFO_RW   0x4000 /* 8 bytes can move through DATA */

#define MSIF_SYSTEM_RESET	0x8000
/* The sequencer needs it, and reads of MSIF_REG_STATUS then clear its events */
#define MSIF_SYSTEM_SRAC	0x4000
/* Interrupt enable, off while the init program runs */
#define MSIF_SYSTEM_INTEN	0x2000
#define MSIF_SYSTEM_DRQSL	0x0020 /* Set after a reset */
#define MSIF_SYSTEM_BSY_MASK	0x0007
#define MSIF_SYSTEM_BSY_DEFAULT 0x0005
/* Host interface mode, the same bits as MS_SYS_*. Neither set: parallel 4 */
#define MSIF_SYSTEM_SERIAL	0x0080
#define MSIF_SYSTEM_PAR8	0x0040

/* TPC codes */
#define MS_TPC_READ_LONG_DATA	0x02
#define MS_TPC_READ_SHORT_DATA	0x03
#define MS_TPC_READ_REG		0x04
#define MS_TPC_GET_INT		0x07
#define MS_TPC_SET_RW_REG_ADRS	0x08
#define MS_TPC_EX_SET_CMD	0x09
#define MS_TPC_WRITE_REG	0x0B
#define MS_TPC_WRITE_SHORT_DATA 0x0C
#define MS_TPC_WRITE_LONG_DATA	0x0D
#define MS_TPC_SET_CMD		0x0E

/* The authentication commands, sent as short and long data */
#define MS_AUTH_CMD_CHALLENGE	0x48 /* The host challenge */
#define MS_AUTH_CMD_RESPONSE	0x49 /* The card's answer and MAC */
#define MS_AUTH_CMD_PROOF	0x4A /* The host's MAC of both challenges */
#define MS_AUTH_CMD_CERTIFICATE 0x4B /* The signed media ID */

#define MS_PARAM_REG_SYS_PARAM 0x10
#define MS_PARAM_REG_TPC_PARAM 0x17

#define MS_INT_REG_CMDNK 0x01
#define MS_INT_REG_BREQ	 0x20
#define MS_INT_REG_ERR	 0x40
#define MS_INT_REG_CED	 0x80

#define MSPRO_CMD_READ_DATA  0x20
#define MSPRO_CMD_WRITE_DATA 0x21
#define MSPRO_CMD_READ_ATRB  0x24
#define MSPRO_CMD_STOP	     0x25

#define MS_STATUS0_WP 0x01

/* The attributes start with a directory, its numbers are big endian */
#define MS_ATRB_SIGNATURE	 0xA5C3
#define MS_ATRB_MAX_ENTRIES	 12
/* The system information entry, XC cards have one of two IDs for theirs */
#define MS_ATRB_ID_SYSTEM	 0x10
#define MS_ATRB_ID_SYSTEM_XC	 0x13
#define MS_ATRB_ID_SYSTEM_XC_ALT 0x14
/* The first byte of the system information */
#define MS_SYSTEM_CLASS_PRO	 0x02
#define MS_SYSTEM_CLASS_XC	 0x03

/* The ID registers, with the names of Linux include/linux/memstick.h */
#define MS_TYPE_DUO		0x00
#define MS_TYPE_PRO		0x01
#define MS_TYPE_LEGACY		0xFF
#define MS_CATEGORY_STORAGE_DUO 0x00
#define MS_CATEGORY_IO		0x01
#define MS_CATEGORY_IO_LAST	0x7F /* The I/O cards before PRO end here */
#define MS_CATEGORY_IO_PRO	0x10
#define MS_CLASS_ROM		0x01
#define MS_CLASS_WP		0x03
/* The interface modes of a PRO card, the second one is PRO-HG */
#define MS_IF_MODE_PRO		0x00
#define MS_IF_MODE_PRO_HG	0x07

/* The interface clock for each bus mode, at its full rate */
#define MSIF_CLOCK_SERIAL \
	(PERVASIVE_MSIF_CLOCK_FAST | PERVASIVE_MSIF_CLOCK_SERIAL)
#define MSIF_CLOCK_PARALLEL_4 \
	(PERVASIVE_MSIF_CLOCK_FAST | PERVASIVE_MSIF_CLOCK_PARALLEL_4)
#define MSIF_CLOCK_PARALLEL_8 \
	(PERVASIVE_MSIF_CLOCK_FAST | PERVASIVE_MSIF_CLOCK_PARALLEL_8)

#define MS_SYS_PAM    0x08
#define MS_SYS_PAR4   0x00
#define MS_SYS_PAR8   0x40
#define MS_SYS_SERIAL 0x80

/* What the ID registers say the card is */
enum ms_media {
	MS_MEDIA_NONE,	 /* Not one the driver knows */
	MS_MEDIA_LEGACY, /* Storage before Memory Stick PRO */
	MS_MEDIA_PRO,	 /* Memory Stick PRO storage */
	MS_MEDIA_IO,	 /* An I/O card before PRO */
	MS_MEDIA_PRO_IO,
};

/* The bus modes of ms_set_bus_mode() */
enum msif_bus_mode {
	MSIF_BUS_MODE_SERIAL,
	MSIF_BUS_MODE_PARALLEL_LEGACY, /* 4 bits, a Memory Stick before PRO */
	MSIF_BUS_MODE_PARALLEL_4,
	MSIF_BUS_MODE_PARALLEL_8,
};

/*
 * How many times to read the status and INT registers before giving up.
 * Both last about 4 s, longer than the slowest card command takes.
 */
#define MS_POLL_TRIES	 16000000
#define MS_REG_INT_TRIES 600000

/* Status and ID registers */
struct ms_status_registers {
	uint8_t reserved;
	uint8_t interrupt;
	uint8_t status0;
	uint8_t status1;
	uint8_t type;
	uint8_t if_mode;
	uint8_t category;
	uint8_t class;
};
static_assert(sizeof(struct ms_status_registers) == 8);

struct ms_atrb_entry {
	uint8_t address[4]; /* In bytes from the start of the attributes */
	uint8_t size[4];
	uint8_t id;
	uint8_t reserved[3];
};
static_assert(sizeof(struct ms_atrb_entry) == 12);

struct ms_atrb_directory {
	uint8_t signature[2];
	uint8_t version[2];
	uint8_t count;
	uint8_t reserved[11];
	struct ms_atrb_entry entries[MS_ATRB_MAX_ENTRIES];
};
static_assert(sizeof(struct ms_atrb_directory) == 160);

/* The system information, the capacity sits elsewhere on XC cards */
struct ms_system_info {
	uint8_t class;
	uint8_t reserved0;
	uint8_t block_size[2]; /* In units */
	uint8_t block_count[2];
	union {
		uint8_t user_block_count[2];
		uint8_t xc_user_block_count[4];
	};
	uint8_t reserved1[2];
	uint8_t assembly_date[8];
	uint8_t serial_number[4];
	uint8_t assembly_maker;
	uint8_t assembly_model[3];
	uint8_t memory_maker[2];
	uint8_t memory_model[2];
	uint8_t xc_block_size[4]; /* In units */
	uint8_t vcc;
	uint8_t vpp;
	uint8_t controller_number[2];
	uint8_t controller_function[2];
	uint8_t start_sector[2];
	uint8_t unit_size[2]; /* In bytes */
	uint8_t reserved2[50];
};
static_assert(sizeof(struct ms_system_info) == 96);

/* What the card's MAC covers: its response, then the host challenge */
struct msif_auth_mac1_data {
	uint8_t media_id[0x10];
	uint8_t media_info[0x8]; /* Media parameters, the capacity exponent */
	uint8_t card_challenge[0x8];
	uint8_t host_challenge[8];
};
static_assert(sizeof(struct msif_auth_mac1_data) == 0x28);

/* What the host's proof covers: both challenges */
struct msif_auth_mac2_data {
	uint8_t host_challenge[0x8];
	uint8_t card_challenge[0x8];
};
static_assert(sizeof(struct msif_auth_mac2_data) == 0x10);

/* MS_AUTH_CMD_CHALLENGE */
struct msif_auth_challenge {
	uint8_t host_challenge[0x8];
	uint8_t key_generation; /* Of the master key */
	uint8_t reserved[0x17];
};
static_assert(sizeof(struct msif_auth_challenge) == 0x20);

/* MS_AUTH_CMD_RESPONSE */
struct msif_auth_response {
	uint8_t media_id[0x10];
	uint8_t media_info[0x8];
	uint8_t card_challenge[0x8];
	uint8_t mac[0x08];
	uint8_t reserved[0x18];
};
static_assert(sizeof(struct msif_auth_response) == 0x40);

/* MS_AUTH_CMD_PROOF */
struct msif_auth_proof {
	uint8_t mac[0x8];
	uint8_t reserved[0x18];
};
static_assert(sizeof(struct msif_auth_proof) == 0x20);

static_assert(sizeof(struct msif_dma_desc) == 12);

/*
 * Sequencer program run on the serial bus after a reset. It polls GET_INT
 * until the card sets CED, up to 1000 times, then puts out whether the card is
 * writable. It halts with code 5 if
 * CED never comes or the card reports ERR without CMDNK.
 */
/* clang-format off */
static const uint16_t msif_seq_init_program[] = {
	/* 0 */  MSIF_SEQ_B(2 - 0),
	/* 1 */  MSIF_SEQ_NOP,
	/* 2 */  MSIF_SEQ_SET_CODE(0),
	/* 4 */  MSIF_SEQ_SET_COUNT(1000),
	/* 6 */  MSIF_SEQ_DELAY(MSIF_SEQ_TIME_7_5_MS),
	/* 7 */  MSIF_SEQ_READ_INT(MS_TPC_GET_INT, 1),
	/* 9 */  MSIF_SEQ_TEST_HIGH_ALL(MSIF_SEQ_INT_SERIAL, MS_INT_REG_CED),
	/* 12 */ MSIF_SEQ_BEQ(17 - 12),
	/* 13 */ MSIF_SEQ_COUNT_DOWN(),
	/* 15 */ MSIF_SEQ_BEQ(35 - 15),		/* Gave up */
	/* 16 */ MSIF_SEQ_B(6 - 16),
	/* 17 */ MSIF_SEQ_READ_INT(MS_TPC_GET_INT, 1),
	/* 19 */ MSIF_SEQ_TEST_HIGH_ALL(MSIF_SEQ_INT_SERIAL, MS_INT_REG_ERR),
	/* 22 */ MSIF_SEQ_BEQ(27 - 22),
	/* 23 */ MSIF_SEQ_PUT_OUTPUT(MSIF_SEQ_OUTPUT_WRITABLE),
	/* 26 */ MSIF_SEQ_HALT(0),
	/* 27 */ MSIF_SEQ_TEST_HIGH_ALL(MSIF_SEQ_LAST, MS_INT_REG_CMDNK),
	/* 30 */ MSIF_SEQ_BNE(35 - 30),
	/* 31 */ MSIF_SEQ_PUT_OUTPUT(MSIF_SEQ_OUTPUT_READ_ONLY),
	/* 34 */ MSIF_SEQ_B(26 - 34),
	/* 35 */ MSIF_SEQ_HALT(5),
};
/* clang-format on */

/*
 * Sequencer program for a sector read in the parallel bus modes. It sends
 * EX_SET_CMD with the bytes written to MSIF_REG_SEQ_COMMAND, then reads one
 * 512 byte sector per loop into the DMA channel until the sector count runs
 * out. On an error it halts with a code in MSIF_REG_SEQ_RESULT, after
 * sending STOP for some of them.
 */
/* clang-format off */
static const uint16_t msif_seq_read_program[] = {
	/* 0 */  MSIF_SEQ_B(2 - 0),
	/* 1 */  MSIF_SEQ_WAIT(MSIF_SEQ_TIME_1_MS),	/* End of every error path */
	/* 2 */  MSIF_SEQ_SEND_COMMAND(MS_TPC_EX_SET_CMD, 7),
	/* 4 */  MSIF_SEQ_WAIT(MSIF_SEQ_TIME_750_MS),
	/* 5 */  MSIF_SEQ_TEST_NONE(MSIF_SEQ_INT, MS_INT_REG_ERR | MS_INT_REG_CMDNK),
	/* 8 */  MSIF_SEQ_BNE(28 - 8),
	/* 9 */  MSIF_SEQ_TEST_NONE(MSIF_SEQ_LAST, MS_INT_REG_CED | MS_INT_REG_BREQ),
	/* 12 */ MSIF_SEQ_BEQ(56 - 12),
	/* 13 */ MSIF_SEQ_DMA_READ(MS_TPC_READ_LONG_DATA, MSIF_SECTOR_SIZE),
	/* 15 */ MSIF_SEQ_WAIT(MSIF_SEQ_TIME_750_MS),
	/* 16 */ MSIF_SEQ_TEST_NONE(MSIF_SEQ_INT, MS_INT_REG_ERR),
	/* 19 */ MSIF_SEQ_BNE(35 - 19),
	/* 20 */ MSIF_SEQ_TEST_NONE(MSIF_SEQ_LAST, MS_INT_REG_CED | MS_INT_REG_BREQ),
	/* 23 */ MSIF_SEQ_BEQ(56 - 23),
	/* 24 */ MSIF_SEQ_COUNT_DOWN(),
	/* 26 */ MSIF_SEQ_BNE(13 - 26),		/* Next sector */
	/* 27 */ MSIF_SEQ_HALT(0),
	/* 28 */ MSIF_SEQ_TEST_BITS(MSIF_SEQ_LAST, MS_INT_REG_CMDNK, 0),
	/* 31 */ MSIF_SEQ_BEQ(35 - 31),
	/* 32 */ MSIF_SEQ_SET_CODE(1),
	/* 34 */ MSIF_SEQ_B(1 - 34),
	/* 35 */ MSIF_SEQ_SEND_INLINE(MS_TPC_EX_SET_CMD, 7, MSPRO_CMD_STOP << 8, 0, 0, 0),
	/* 41 */ MSIF_SEQ_WAIT(MSIF_SEQ_TIME_750_MS),
	/* 42 */ MSIF_SEQ_TEST_BITS(MSIF_SEQ_INT,
		MS_INT_REG_CED | MS_INT_REG_CMDNK, MS_INT_REG_CED),
	/* 45 */ MSIF_SEQ_BNE(49 - 45),
	/* 46 */ MSIF_SEQ_SET_CODE(11),
	/* 48 */ MSIF_SEQ_B(1 - 48),
	/* 49 */ MSIF_SEQ_TEST_BITS(MSIF_SEQ_LAST, MS_INT_REG_CMDNK, 0),
	/* 52 */ MSIF_SEQ_BNE(56 - 52),
	/* 53 */ MSIF_SEQ_SET_CODE(4),
	/* 55 */ MSIF_SEQ_B(1 - 55),
	/* 56 */ MSIF_SEQ_SET_CODE(3),
	/* 58 */ MSIF_SEQ_B(1 - 58),
};

/* The same for a sector write. It sends no STOP */
static const uint16_t msif_seq_write_program[] = {
	/* 0 */  MSIF_SEQ_B(2 - 0),
	/* 1 */  MSIF_SEQ_WAIT(MSIF_SEQ_TIME_1_MS),	/* End of every error path */
	/* 2 */  MSIF_SEQ_SEND_COMMAND(MS_TPC_EX_SET_CMD, 7),
	/* 4 */  MSIF_SEQ_WAIT(MSIF_SEQ_TIME_LONG),
	/* 5 */  MSIF_SEQ_TEST_NONE(MSIF_SEQ_INT, MS_INT_REG_ERR | MS_INT_REG_CMDNK),
	/* 8 */  MSIF_SEQ_BNE(28 - 8),
	/* 9 */  MSIF_SEQ_TEST_NONE(MSIF_SEQ_LAST, MS_INT_REG_CED | MS_INT_REG_BREQ),
	/* 12 */ MSIF_SEQ_BEQ(49 - 12),
	/* 13 */ MSIF_SEQ_DMA_WRITE(MS_TPC_WRITE_LONG_DATA, MSIF_SECTOR_SIZE),
	/* 15 */ MSIF_SEQ_WAIT(MSIF_SEQ_TIME_LONG),
	/* 16 */ MSIF_SEQ_COUNT_DOWN(),
	/* 18 */ MSIF_SEQ_BNE(5 - 18),		/* Next sector */
	/* 19 */ MSIF_SEQ_TEST_NONE(MSIF_SEQ_INT, MS_INT_REG_ERR | MS_INT_REG_CMDNK),
	/* 22 */ MSIF_SEQ_BNE(28 - 22),
	/* 23 */ MSIF_SEQ_TEST_NONE(MSIF_SEQ_LAST, MS_INT_REG_CED | MS_INT_REG_BREQ),
	/* 26 */ MSIF_SEQ_BEQ(49 - 26),
	/* 27 */ MSIF_SEQ_HALT(0),
	/* 28 */ MSIF_SEQ_TEST_BITS(MSIF_SEQ_LAST,
		MS_INT_REG_ERR | MS_INT_REG_CMDNK, MS_INT_REG_ERR),
	/* 31 */ MSIF_SEQ_BNE(35 - 31),
	/* 32 */ MSIF_SEQ_SET_CODE(3),
	/* 34 */ MSIF_SEQ_B(1 - 34),
	/* 35 */ MSIF_SEQ_TEST_BITS(MSIF_SEQ_LAST,
		MS_INT_REG_ERR | MS_INT_REG_CMDNK,
		MS_INT_REG_ERR | MS_INT_REG_CMDNK),
	/* 38 */ MSIF_SEQ_BNE(42 - 38),
	/* 39 */ MSIF_SEQ_SET_CODE(10),
	/* 41 */ MSIF_SEQ_B(1 - 41),
	/* 42 */ MSIF_SEQ_TEST_BITS(MSIF_SEQ_LAST, MS_INT_REG_CMDNK, 0),
	/* 45 */ MSIF_SEQ_BEQ(49 - 45),
	/* 46 */ MSIF_SEQ_SET_CODE(1),
	/* 48 */ MSIF_SEQ_B(1 - 48),
	/* 49 */ MSIF_SEQ_SET_CODE(4),
	/* 51 */ MSIF_SEQ_B(1 - 51),
};
/* clang-format on */

/*
 * The MagicGate master key of MSIF_MASTER_KEY_GENERATION. A card's own key
 * is this key encrypting its media ID.
 */
static const uint8_t msif_master_key[MSIF_MASTER_KEY_SIZE] = {
	0xD4, 0x19, 0xA2, 0xEB, 0x9D, 0x61, 0xA5, 0x2F, 0x4F, 0xA2, 0x8B,
	0x27, 0xE3, 0x2F, 0xCD, 0xD7, 0xE0, 0x04, 0x8D, 0x44, 0x3D, 0x63,
	0xC9, 0x2C, 0x0B, 0x27, 0x13, 0x55, 0x41, 0xD9, 0x2E, 0xC4,
};

/* There is no random source yet, so the host challenge is fixed */
static void auth_get_random_data(uint8_t *buf, int size)
{
	memset(buf, 0, size);
}

/*
 * Read and ack the status. A read can clear the event bits, so a TPC keeps
 * the ones it saw in status. Returns the bits read this time.
 */
static uint32_t ms_read_status(uint32_t *status)
{
	const uint32_t tmp = read16(MSIF_BASE + MSIF_REG_STATUS);

	write16(tmp, MSIF_BASE + MSIF_REG_STATUS);
	*status |= tmp;

	return tmp;
}

/* Drop the events of earlier TPCs, then send this one */
static inline void ms_tpc(uint32_t tpc, uint32_t size, uint32_t *status)
{
	write16(read16(MSIF_BASE + MSIF_REG_STATUS),
		MSIF_BASE + MSIF_REG_STATUS);
	*status = 0;

	write16((tpc << MSIF_COMMAND_TPC_SHIFT) |
			(size & MSIF_COMMAND_SIZE_MASK),
		MSIF_BASE + MSIF_REG_COMMAND);
}

static int ms_wait_ready(uint32_t *status)
{
	uint32_t tries = MS_POLL_TRIES;

	do {
		ms_read_status(status);
	} while (!(*status & (MSIF_STATUS_READY | MSIF_STATUS_TIMEOUT |
			      MSIF_STATUS_CRC_ERROR)) &&
		 --tries);

	if (!tries || (*status & MSIF_STATUS_TIMEOUT))
		return MSIF_ERROR_TIMEOUT;
	if (*status & MSIF_STATUS_CRC_ERROR)
		return MSIF_ERROR_CRC;

	return MSIF_OK;
}

/* Whether the FIFO can be accessed is a level, not an event */
static int ms_wait_fifo_rw(uint32_t *status)
{
	if (!POLL_UNTIL(ms_read_status(status) & MSIF_STATUS_FIFO_RW,
			MS_POLL_TRIES)) {
		return MSIF_ERROR_TIMEOUT;
	}

	return MSIF_OK;
}

static int ms_wait_msint(uint32_t *status)
{
	if (!POLL_UNTIL((ms_read_status(status), *status & MSIF_STATUS_MSINT),
			MS_POLL_TRIES)) {
		return MSIF_ERROR_TIMEOUT;
	}

	return MSIF_OK;
}

static int ms_wait_not_reset(void)
{
	if (!POLL_UNTIL(
		    !(read16(MSIF_BASE + MSIF_REG_SYSTEM) & MSIF_SYSTEM_RESET),
		    MS_POLL_TRIES)) {
		return MSIF_ERROR_TIMEOUT;
	}

	return MSIF_OK;
}

/* memcpy to and from the FIFO words, the buffer may be unaligned */
static int ms_fifo_read(void *buff, uint32_t size, uint32_t *status)
{
	uint32_t data[2];
	uint8_t *ptr = buff;

	while (size > 8) {
		if (ms_wait_fifo_rw(status))
			return MSIF_ERROR_TIMEOUT;

		data[0] = read32(MSIF_BASE + MSIF_REG_DATA);
		data[1] = read32(MSIF_BASE + MSIF_REG_DATA);
		memcpy(ptr, data, sizeof(data));

		ptr += sizeof(data);
		size -= sizeof(data);
	}

	if (size > 0) {
		if (ms_wait_fifo_rw(status))
			return MSIF_ERROR_TIMEOUT;

		data[0] = read32(MSIF_BASE + MSIF_REG_DATA);
		data[1] = read32(MSIF_BASE + MSIF_REG_DATA);

		memcpy(ptr, data, size);
	}

	return MSIF_OK;
}

static int ms_fifo_write(const void *buff, uint32_t size, uint32_t *status)
{
	uint32_t data[2];
	const uint8_t *ptr = buff;

	while (size > 8) {
		if (ms_wait_fifo_rw(status))
			return MSIF_ERROR_TIMEOUT;

		memcpy(data, ptr, sizeof(data));
		write32(data[0], MSIF_BASE + MSIF_REG_DATA);
		write32(data[1], MSIF_BASE + MSIF_REG_DATA);

		ptr += sizeof(data);
		size -= sizeof(data);
	}

	if (size > 0) {
		if (ms_wait_fifo_rw(status))
			return MSIF_ERROR_TIMEOUT;

		memcpy(data, ptr, size);
		memset((char *)data + size, 0, sizeof(data) - size);

		write32(data[0], MSIF_BASE + MSIF_REG_DATA);
		write32(data[1], MSIF_BASE + MSIF_REG_DATA);
	}

	return MSIF_OK;
}

/*
 * Send a TPC and move its data through the FIFO, then wait until it is done
 * and, with wait_int, until the card raised INT
 */
static int ms_tpc_read(uint32_t tpc, void *buff, uint32_t size, bool wait_int)
{
	uint32_t status;
	int ret;

	ms_tpc(tpc, size, &status);
	ret = ms_fifo_read(buff, size, &status);
	if (ret)
		return ret;

	ret = ms_wait_ready(&status);
	if (ret || !wait_int)
		return ret;

	return ms_wait_msint(&status);
}

static int ms_tpc_write(uint32_t tpc, const void *buff, uint32_t size,
			bool wait_int)
{
	uint32_t status;
	int ret;

	ms_tpc(tpc, size, &status);
	ret = ms_fifo_write(buff, size, &status);
	if (ret)
		return ret;

	ret = ms_wait_ready(&status);
	if (ret || !wait_int)
		return ret;

	return ms_wait_msint(&status);
}

static int ms_set_rw_reg_adrs(uint8_t read_addr, uint32_t read_size,
			      uint8_t write_addr, uint32_t write_size)
{
	uint8_t buff[4];

	buff[0] = read_addr;
	buff[1] = read_size;
	buff[2] = write_addr;
	buff[3] = write_size;

	return ms_tpc_write(MS_TPC_SET_RW_REG_ADRS, buff, sizeof(buff), false);
}

static int ms_read_reg(uint8_t addr, void *buff, uint32_t size)
{
	const int ret = ms_set_rw_reg_adrs(addr, size, 0, 0);

	if (ret)
		return ret;

	return ms_tpc_read(MS_TPC_READ_REG, buff, size, false);
}

static int ms_write_reg(uint8_t addr, const void *buff, uint32_t size)
{
	const int ret = ms_set_rw_reg_adrs(0, 0, addr, size);

	if (ret)
		return ret;

	return ms_tpc_write(MS_TPC_WRITE_REG, buff, size, false);
}

static int ms_get_reg_int(uint8_t *reg_int)
{
	return ms_tpc_read(MS_TPC_GET_INT, reg_int, sizeof(*reg_int), false);
}

/*
 * Poll the card INT register until one of bits is set. ERR or CMDNK end the
 * wait early, the card failed or refused the command.
 */
static int ms_reg_int_wait(uint8_t bits)
{
	uint8_t reg_int;
	int ret = MSIF_ERROR_TIMEOUT;

	for (uint32_t tries = MS_REG_INT_TRIES; tries; tries--) {
		ret = ms_get_reg_int(&reg_int);
		if (ret)
			continue;
		if (reg_int & (MS_INT_REG_ERR | MS_INT_REG_CMDNK))
			return MSIF_ERROR_CARD;
		if (reg_int & bits)
			return MSIF_OK;
	}

	return ret ? ret : MSIF_ERROR_TIMEOUT;
}

static int ms_set_short_data_size(uint32_t size)
{
	uint8_t tpc_param;

	if (size == 32)
		tpc_param = 0;
	else if (size == 64)
		tpc_param = 1;
	else if (size == 128)
		tpc_param = 2;
	else if (size == 256)
		tpc_param = 3;
	else
		return MSIF_ERROR_ARGUMENT;

	return ms_write_reg(MS_PARAM_REG_TPC_PARAM, &tpc_param,
			    sizeof(tpc_param));
}

/* EX_SET_CMD of a one sector command, then wait until the card wants data */
static int ms_ex_set_cmd(uint8_t cmd, uint32_t address)
{
	const uint32_t count = 1;
	uint8_t data[7];
	int ret;

	data[0] = cmd;
	data[1] = (count >> 8) & 0xFF;
	data[2] = count & 0xFF;
	data[3] = (address >> 24) & 0xFF;
	data[4] = (address >> 16) & 0xFF;
	data[5] = (address >> 8) & 0xFF;
	data[6] = address & 0xFF;

	ret = ms_tpc_write(MS_TPC_EX_SET_CMD, data, sizeof(data), true);
	if (ret)
		return ret;

	return ms_reg_int_wait(MS_INT_REG_BREQ);
}

/* A one sector read command through the FIFO */
static int ms_read_long_data(uint8_t cmd, uint32_t address, void *buff)
{
	int ret = ms_ex_set_cmd(cmd, address);

	if (ret)
		return ret;

	ret = ms_tpc_read(MS_TPC_READ_LONG_DATA, buff, MSIF_SECTOR_SIZE, true);
	if (ret)
		return ret;

	return ms_reg_int_wait(MS_INT_REG_CED);
}

/* A one sector write command through the FIFO, the same steps as a read */
static int ms_write_long_data(uint8_t cmd, uint32_t address, const void *buff)
{
	int ret = ms_ex_set_cmd(cmd, address);

	if (ret)
		return ret;

	ret = ms_tpc_write(MS_TPC_WRITE_LONG_DATA, buff, MSIF_SECTOR_SIZE,
			   true);
	if (ret)
		return ret;

	return ms_reg_int_wait(MS_INT_REG_CED);
}

/* Reset the sequencer and restore the config register afterwards */
static int msif_seq_reset(void)
{
	uint32_t val;
	uint16_t tmp;

	val = read32(MSIF_BASE + MSIF_REG_CONFIG);

	tmp = read16(MSIF_BASE + MSIF_REG_SEQ_RESET);
	tmp |= MSIF_SEQ_RESET_START;
	write16(tmp, MSIF_BASE + MSIF_REG_SEQ_RESET);

	/* Give up if it never leaves reset, so a stuck sequencer cannot hang */
	if (!POLL_UNTIL(!(read16(MSIF_BASE + MSIF_REG_SEQ_RESET) &
			  MSIF_SEQ_RESET_START),
			POLL_TRIES)) {
		return MSIF_ERROR_TIMEOUT;
	}

	write32(val, MSIF_BASE + MSIF_REG_CONFIG);

	tmp = read16(MSIF_BASE + MSIF_REG_SEQ_RESET);
	tmp |= MSIF_SEQ_RESET_UNK2;
	write16(tmp, MSIF_BASE + MSIF_REG_SEQ_RESET);

	return MSIF_OK;
}

static void msif_seq_load(const uint16_t *program, uint32_t count)
{
	write16(0, MSIF_BASE + MSIF_REG_SEQ_ADDRESS);
	for (uint32_t i = 0; i < count; i++)
		write16(program[i], MSIF_BASE + MSIF_REG_SEQ_PROGRAM);
}

/* Queue a sector command for the EX_SET_CMD of the loaded program */
static void msif_seq_set_command(uint16_t control, uint8_t cmd, uint32_t sector,
				 uint32_t count)
{
	write16(count, MSIF_BASE + MSIF_REG_SEQ_SECTOR_COUNT);
	write16(control, MSIF_BASE + MSIF_REG_SEQ_CONTROL);
	clrbits32(MSIF_BASE + MSIF_REG_SEQ_CONFIG, MSIF_SEQ_CONFIG_UNK_MASK);

	write8(cmd, MSIF_BASE + MSIF_REG_SEQ_COMMAND);
	write8(count >> 8, MSIF_BASE + MSIF_REG_SEQ_COMMAND);
	write8(count, MSIF_BASE + MSIF_REG_SEQ_COMMAND);
	write8(sector >> 24, MSIF_BASE + MSIF_REG_SEQ_COMMAND);
	write8(sector >> 16, MSIF_BASE + MSIF_REG_SEQ_COMMAND);
	write8(sector >> 8, MSIF_BASE + MSIF_REG_SEQ_COMMAND);
	write8(sector, MSIF_BASE + MSIF_REG_SEQ_COMMAND);
}

static void msif_seq_ack_done(void)
{
	const uint16_t control = read16(MSIF_BASE + MSIF_REG_SEQ_CONTROL);

	if (control & MSIF_SEQ_CONTROL_DONE) {
		write16(control | MSIF_SEQ_CONTROL_DONE_ACK,
			MSIF_BASE + MSIF_REG_SEQ_CONTROL);
	}
}

static bool msif_seq_wait_done(uint32_t timeout_us)
{
	return POLL_UNTIL_US(read16(MSIF_BASE + MSIF_REG_SEQ_CONTROL) &
				     MSIF_SEQ_CONTROL_DONE,
			     timeout_us);
}

/* Run the loaded program from the start and wait until it halts */
static int msif_seq_run(void)
{
	uint16_t result;

	write16(0, MSIF_BASE + MSIF_REG_SEQ_ADDRESS);
	dsb();
	write16(read16(MSIF_BASE + MSIF_REG_SEQ_CONTROL) |
			MSIF_SEQ_CONTROL_START,
		MSIF_BASE + MSIF_REG_SEQ_CONTROL);

	if (!msif_seq_wait_done(MSIF_SEQ_TIMEOUT_US)) {
		/* Clearing START cancels it, reset it if it does not stop */
		write16(read16(MSIF_BASE + MSIF_REG_SEQ_CONTROL) &
				~MSIF_SEQ_CONTROL_START,
			MSIF_BASE + MSIF_REG_SEQ_CONTROL);
		if (msif_seq_wait_done(MSIF_SEQ_CANCEL_TIMEOUT_US))
			msif_seq_ack_done();
		else
			msif_seq_reset();
		return MSIF_ERROR_TIMEOUT;
	}
	msif_seq_ack_done();
	dsb();

	/* The program sets a nonzero code when the card failed a step */
	result = read16(MSIF_BASE + MSIF_REG_SEQ_RESULT);
	if (result & MSIF_SEQ_RESULT_ENDED) {
		return (result & MSIF_SEQ_RESULT_CODE_MASK) ? MSIF_ERROR_CARD
							    : MSIF_OK;
	}
	if (!(result & MSIF_SEQ_RESULT_STOPPED))
		return MSIF_ERROR_CARD;
	if ((read16(MSIF_BASE + MSIF_REG_SEQ_ADDRESS) &
	     MSIF_SEQ_ADDRESS_PC_MASK) != MSIF_SEQ_ADDRESS_PC_ERROR) {
		return MSIF_ERROR_CARD;
	}

	return read16(MSIF_BASE + MSIF_REG_SEQ_CODE) ? MSIF_ERROR_CARD
						     : MSIF_OK;
}

/*
 * Point the sector channel at buff. The payload runs with the MMU off, so
 * buff is a physical address.
 */
static void msif_dma_set(const struct msif_device *dev, const void *buff,
			 uint32_t size)
{
	uintptr_t addr = (uintptr_t)buff;
	struct msif_dma_desc *desc = dev->dma_desc;

	while (size > 0) {
		const uint32_t chunk = min(size, MSIF_DMA_CHUNK_SIZE);

		desc->addr = addr;
		desc->next = (uintptr_t)(desc + 1);
		desc->control = MSIF_DMA_CONTROL_ENABLE |
				MSIF_DMA_CONTROL_NEXT |
				MSIF_DMA_CONTROL_BURST_64 | (chunk >> 2);
		addr += chunk;
		size -= chunk;
		desc++;
	}
	desc[-1].next = 0;
	desc[-1].control &= ~MSIF_DMA_CONTROL_NEXT;

	/* The first descriptor goes into the channel itself, the rest after */
	dsb();
	write32(dev->dma_desc[0].addr,
		MSIF_BASE + MSIF_REG_DMA_ADDRESS(MSIF_DMA_CHANNEL_SECTORS));
	write32(dev->dma_desc[0].next,
		MSIF_BASE + MSIF_REG_DMA_NEXT(MSIF_DMA_CHANNEL_SECTORS));
	write32(dev->dma_desc[0].control,
		MSIF_BASE + MSIF_REG_DMA_CONTROL(MSIF_DMA_CHANNEL_SECTORS));
}

static void msif_dma_clear(void)
{
	write32(0, MSIF_BASE + MSIF_REG_DMA_CONTROL(0));
	write32(0, MSIF_BASE + MSIF_REG_DMA_CONTROL(1));
}

/* Run program for count sectors at sector, the data moving through buff */
static int msif_seq_transfer(const struct msif_device *dev,
			     const uint16_t *program, uint32_t program_size,
			     uint16_t control, uint8_t cmd, uint32_t sector,
			     uint32_t count, const void *buff)
{
	int ret;

	/* So the wait only sees this command finish */
	msif_seq_ack_done();
	if (read16(MSIF_BASE + MSIF_REG_SEQ_CONTROL) & MSIF_SEQ_CONTROL_DONE)
		return MSIF_ERROR_BUSY;

	msif_seq_load(program, program_size);
	msif_seq_set_command(control, cmd, sector, count);
	msif_dma_set(dev, buff, count * MSIF_SECTOR_SIZE);
	ret = msif_seq_run();
	msif_dma_clear();

	return ret;
}

static void msif_set_clock_for_bus_mode(enum msif_bus_mode bus_mode)
{
	uint32_t clock;

	switch (bus_mode) {
	case MSIF_BUS_MODE_SERIAL:
		clock = MSIF_CLOCK_SERIAL;
		break;
	case MSIF_BUS_MODE_PARALLEL_LEGACY:
	case MSIF_BUS_MODE_PARALLEL_4:
		clock = MSIF_CLOCK_PARALLEL_4;
		break;
	case MSIF_BUS_MODE_PARALLEL_8:
	default:
		clock = MSIF_CLOCK_PARALLEL_8;
		break;
	}

	pervasive_msif_set_clock(clock);
}

static void msif_set_bus_mode(enum msif_bus_mode bus_mode)
{
	uint16_t val;

	val = read16(MSIF_BASE + MSIF_REG_SYSTEM);

	val &= ~(MSIF_SYSTEM_SERIAL | MSIF_SYSTEM_PAR8);
	if (bus_mode == MSIF_BUS_MODE_SERIAL)
		val |= MSIF_SYSTEM_SERIAL;
	else if (bus_mode == MSIF_BUS_MODE_PARALLEL_8)
		val |= MSIF_SYSTEM_PAR8;

	write16(val, MSIF_BASE + MSIF_REG_SYSTEM);

	msif_set_clock_for_bus_mode(bus_mode);
}

static int ms_set_bus_mode(enum msif_bus_mode bus_mode)
{
	uint8_t sys_param;
	int ret;

	switch (bus_mode) {
	case MSIF_BUS_MODE_SERIAL:
		sys_param = MS_SYS_SERIAL;
		break;
	case MSIF_BUS_MODE_PARALLEL_LEGACY:
		sys_param = MS_SYS_SERIAL | MS_SYS_PAM;
		break;
	case MSIF_BUS_MODE_PARALLEL_4:
		sys_param = MS_SYS_PAR4;
		break;
	case MSIF_BUS_MODE_PARALLEL_8:
	default:
		sys_param = MS_SYS_PAR8;
		break;
	}

	ret = ms_write_reg(MS_PARAM_REG_SYS_PARAM, &sys_param,
			   sizeof(sys_param));
	if (ret)
		return ret;

	msif_set_bus_mode(bus_mode);

	return MSIF_OK;
}

/* Replace the config register bits that are clear in keep_mask with val */
static void msif_update_config(uint32_t val, uint32_t keep_mask)
{
	uint32_t reg;

	reg = read32(MSIF_BASE + MSIF_REG_CONFIG);
	reg = (reg & keep_mask) | (val & ~keep_mask);
	write32(reg, MSIF_BASE + MSIF_REG_CONFIG);
}

/* Wait until the card finished its power up, on the serial bus */
static int msif_seq_init(void)
{
	int ret;

	write16(read16(MSIF_BASE + MSIF_REG_SYSTEM) & ~MSIF_SYSTEM_INTEN,
		MSIF_BASE + MSIF_REG_SYSTEM);
	write16(MSIF_SEQ_CONTROL_INIT, MSIF_BASE + MSIF_REG_SEQ_CONTROL);
	msif_seq_load(msif_seq_init_program, ARRAY_SIZE(msif_seq_init_program));
	ret = msif_seq_run();
	write16(read16(MSIF_BASE + MSIF_REG_SYSTEM) | MSIF_SYSTEM_INTEN,
		MSIF_BASE + MSIF_REG_SYSTEM);
	if (ret)
		return ret;

	/* Take the output of the program, a low byte of 1 means writable */
	read32(MSIF_BASE + MSIF_REG_SEQ_OUTPUT);

	return MSIF_OK;
}

static int msif_reset(void)
{
	uint16_t tmp;
	int ret;

	msif_set_clock_for_bus_mode(MSIF_BUS_MODE_SERIAL);

	ret = msif_seq_reset();
	if (ret)
		return ret;

	/* Reset the interface */
	tmp = read16(MSIF_BASE + MSIF_REG_SYSTEM);
	tmp |= MSIF_SYSTEM_RESET;
	write16(tmp, MSIF_BASE + MSIF_REG_SYSTEM);

	ret = ms_wait_not_reset();
	if (ret)
		return ret;

	tmp = read16(MSIF_BASE + MSIF_REG_SYSTEM);
	tmp &= ~MSIF_SYSTEM_BSY_MASK;
	tmp |= MSIF_SYSTEM_SRAC | MSIF_SYSTEM_BSY_DEFAULT;
	write16(tmp, MSIF_BASE + MSIF_REG_SYSTEM);

	return msif_seq_init();
}

static enum ms_media ms_decode_media(const struct ms_status_registers *status)
{
	const bool class_known =
		status->class >= MS_CLASS_ROM && status->class <= MS_CLASS_WP;

	if (status->type == MS_TYPE_LEGACY || status->type == MS_TYPE_DUO) {
		/*
		 * Storage repeats the type in the category, its class is the
		 * type again or the access it allows
		 */
		if (status->category != status->type) {
			if (status->category >= MS_CATEGORY_IO &&
			    status->category <= MS_CATEGORY_IO_LAST) {
				return MS_MEDIA_IO;
			}
			return MS_MEDIA_NONE;
		}
		return status->class == status->type || class_known
			       ? MS_MEDIA_LEGACY
			       : MS_MEDIA_NONE;
	}

	if (status->type != MS_TYPE_PRO ||
	    (status->if_mode != MS_IF_MODE_PRO &&
	     status->if_mode != MS_IF_MODE_PRO_HG)) {
		return MS_MEDIA_NONE;
	}
	if (status->category == MS_CATEGORY_STORAGE_DUO) {
		return status->class <= MS_CLASS_WP ? MS_MEDIA_PRO
						    : MS_MEDIA_NONE;
	}
	if (status->category == MS_CATEGORY_IO_PRO)
		return MS_MEDIA_PRO_IO;

	return MS_MEDIA_NONE;
}

static int ms_get_media(enum ms_media *media)
{
	struct ms_status_registers status;
	const int ret = ms_read_reg(0, &status, sizeof(status));

	if (ret)
		return ret;

	*media = ms_decode_media(&status);

	return MSIF_OK;
}

/* The card's own key: its media ID encrypted with each AES-128 half of key */
static void auth_derive_card_key(const uint8_t key[32],
				 const uint8_t media_id[16],
				 uint8_t out_key[32])
{
	uint8_t iv[AES_BLOCK_SIZE];
	uint8_t seed_trunc[16];

	memcpy(seed_trunc, media_id, 16);

	memset(iv, 0, AES_BLOCK_SIZE);
	aes128_cbc_encrypt(&out_key[0], seed_trunc, AES_BLOCK_SIZE, &key[0],
			   iv);

	memset(iv, 0, AES_BLOCK_SIZE);
	aes128_cbc_encrypt(&out_key[16], seed_trunc, AES_BLOCK_SIZE, &key[16],
			   iv);
}

static int msif_auth(void)
{
	uint8_t card_key[32];
	int ret;

	uint8_t host_challenge[8];
	auth_get_random_data(host_challenge, sizeof(host_challenge));

	/* Send the host challenge, it opens the authentication */
	struct msif_auth_challenge challenge;
	memcpy(challenge.host_challenge, host_challenge,
	       sizeof(host_challenge));
	challenge.key_generation = MSIF_MASTER_KEY_GENERATION;
	memset(challenge.reserved, 0, sizeof(challenge.reserved));
	ret = msif_write_short_data(MS_AUTH_CMD_CHALLENGE, &challenge,
				    sizeof(challenge));
	if (ret)
		return ret;

	/* Get the card's response */
	struct msif_auth_response response = {};
	ret = msif_read_short_data(MS_AUTH_CMD_RESPONSE, &response,
				   sizeof(response));
	if (ret)
		return ret;

	auth_derive_card_key(msif_master_key, response.media_id, card_key);

	/* MAC the response and the host challenge */
	struct msif_auth_mac1_data mac1_data;
	memcpy(mac1_data.media_id, response.media_id,
	       sizeof(mac1_data.media_id));
	memcpy(mac1_data.media_info, response.media_info,
	       sizeof(mac1_data.media_info));
	memcpy(mac1_data.card_challenge, response.card_challenge,
	       sizeof(mac1_data.card_challenge));
	memcpy(mac1_data.host_challenge, host_challenge,
	       sizeof(mac1_data.host_challenge));

	uint8_t mac1[DES_BLOCK_SIZE];
	des3_cmac(mac1, &mac1_data, sizeof(mac1_data), card_key);

	/* A card with another key, or none, sends a different MAC */
	if (memcmp(mac1, response.mac, sizeof(mac1)))
		return MSIF_ERROR_AUTH;

	/* MAC both challenges, the proof the host knows the card key */
	struct msif_auth_mac2_data mac2_data;
	memcpy(mac2_data.host_challenge, mac1_data.host_challenge,
	       sizeof(mac2_data.host_challenge));
	memcpy(mac2_data.card_challenge, response.card_challenge,
	       sizeof(mac2_data.card_challenge));

	uint8_t mac2[DES_BLOCK_SIZE];
	des3_cmac(mac2, &mac2_data, sizeof(mac2_data), card_key);

	/* Send the proof to complete the authentication */
	struct msif_auth_proof proof;
	memcpy(proof.mac, mac2, sizeof(proof.mac));
	memset(proof.reserved, 0, sizeof(proof.reserved));
	return msif_write_short_data(MS_AUTH_CMD_PROOF, &proof, sizeof(proof));
}

void msif_init(struct msif_device *dev)
{
	*dev = (struct msif_device){
		.dma = true,
	};

	pervasive_msif_reset_enable();
	pervasive_msif_set_clock(MSIF_CLOCK_SERIAL);
	pervasive_msif_reset_disable();
	pervasive_msif_clock_enable();
}

int msif_setup(void)
{
	const struct msif_config *config = &board_get()->msif;
	uint32_t soc_revision;
	enum ms_media media;
	int ret;

	/*
	 * A card that an earlier payload set up fails the setup with
	 * MSIF_ERROR_CARD until it is powered off, so start from power on
	 */
	if (syscon_msif_set_power(false) < 0)
		return MSIF_ERROR_POWER;
	mdelay(MSIF_POWER_OFF_MS);
	if (syscon_msif_set_power(true) < 0)
		return MSIF_ERROR_POWER;
	mdelay(MSIF_POWER_ON_MS);

	ret = msif_reset();
	if (ret)
		return ret;

	ret = ms_get_media(&media);
	if (ret)
		return ret;

	soc_revision =
		pervasive_get_soc_revision() & PERVASIVE_SOC_REVISION_MASK;

	if (soc_revision == PERVASIVE_SOC_REVISION_0)
		msif_update_config(config->soc_rev0, MSIF_CONFIG_KEEP_REV0);
	else if (soc_revision == PERVASIVE_SOC_REVISION_1)
		msif_update_config(config->soc_rev1, MSIF_CONFIG_KEEP_REV1);

	/* Only Memory Stick PRO storage, older and I/O cards stay serial */
	if (media != MS_MEDIA_PRO)
		return MSIF_ERROR_UNSUPPORTED;

	ret = ms_set_bus_mode(MSIF_BUS_MODE_PARALLEL_4);
	if (ret)
		return ret;

	return msif_auth();
}

static int ms_get_write_protected(bool *write_protected)
{
	struct ms_status_registers status;
	const int ret = ms_read_reg(0, &status, sizeof(status));

	if (ret)
		return ret;

	*write_protected = status.status0 & MS_STATUS0_WP;

	return MSIF_OK;
}

static bool ms_is_system_info(const struct ms_atrb_entry *entry)
{
	return (entry->id == MS_ATRB_ID_SYSTEM ||
		entry->id == MS_ATRB_ID_SYSTEM_XC ||
		entry->id == MS_ATRB_ID_SYSTEM_XC_ALT) &&
	       be_u32_load(entry->size) == sizeof(struct ms_system_info);
}

/* The byte address of the system information, 0 if the page has none */
static uint32_t ms_find_system_info(const uint8_t *page)
{
	const struct ms_atrb_directory *dir = (const void *)page;

	if (be_u16_load(dir->signature) != MS_ATRB_SIGNATURE ||
	    dir->count > MS_ATRB_MAX_ENTRIES) {
		return 0;
	}

	for (uint8_t i = 0; i < dir->count; i++)
		if (ms_is_system_info(&dir->entries[i]))
			return be_u32_load(dir->entries[i].address);

	return 0;
}

/* The capacity in sectors, 0 when the numbers make no sense */
static uint32_t ms_decode_capacity(const struct ms_system_info *system)
{
	const uint32_t unit_sectors =
		be_u16_load(system->unit_size) / MSIF_SECTOR_SIZE;
	uint64_t units;

	if (system->class == MS_SYSTEM_CLASS_PRO) {
		units = (uint64_t)be_u16_load(system->block_size) *
			be_u16_load(system->user_block_count);
	} else if (system->class == MS_SYSTEM_CLASS_XC) {
		units = (uint64_t)be_u32_load(system->xc_block_size) *
			be_u32_load(system->xc_user_block_count);
	} else {
		return 0;
	}

	/* A command takes a 32 bit sector number */
	if (units > UINT32_MAX || units * unit_sectors > UINT32_MAX)
		return 0;

	return units * unit_sectors;
}

/* Read the capacity from the attributes, page by page */
static int ms_get_capacity(uint32_t *sectors)
{
	uint8_t page[MSIF_SECTOR_SIZE];
	struct ms_system_info system;
	int ret = msif_read_atrb(0, page);

	if (ret)
		return ret;

	const uint32_t address = ms_find_system_info(page);
	if (!address)
		return MSIF_ERROR_UNSUPPORTED;

	const uint32_t offset = address % MSIF_SECTOR_SIZE;
	const uint32_t left = MSIF_SECTOR_SIZE - offset;
	const uint32_t first = min(left, sizeof(system));
	uint32_t index = address / MSIF_SECTOR_SIZE;

	if (index) {
		ret = msif_read_atrb(index, page);
		if (ret)
			return ret;
	}
	memcpy(&system, page + offset, first);

	/* It may go on in the next page */
	if (first < sizeof(system)) {
		ret = msif_read_atrb(++index, page);
		if (ret)
			return ret;
		memcpy((uint8_t *)&system + first, page,
		       sizeof(system) - first);
	}

	*sectors = ms_decode_capacity(&system);

	return *sectors ? MSIF_OK : MSIF_ERROR_UNSUPPORTED;
}

int msif_get_info(struct msif_info *info)
{
	bool write_protected;
	const int ret = ms_get_write_protected(&write_protected);

	memset(info, 0, sizeof(*info));
	if (ret)
		return ret;

	info->write_protected = write_protected;

	return ms_get_capacity(&info->sectors);
}

int msif_read_sector(uint32_t sector, void *buff)
{
	return ms_read_long_data(MSPRO_CMD_READ_DATA, sector, buff);
}

/*
 * The same limits with and without DMA, so callers work either way. The
 * range must not wrap past the last sector.
 */
static bool msif_sectors_valid(uint32_t sector, uint32_t count,
			       const void *buff)
{
	return buff && count <= MSIF_MAX_SECTORS &&
	       count - 1 <= UINT32_MAX - sector;
}

/*
 * By DMA when it is on, there are descriptors and buff is aligned for it,
 * else through the FIFO
 */
static bool msif_use_dma(const struct msif_device *dev, const void *buff)
{
	return dev->dma && dev->dma_desc &&
	       !((uintptr_t)buff & (MSIF_DMA_ALIGN - 1));
}

/*
 * Run program over count sectors by DMA, in as many commands as the
 * descriptors need
 */
static int msif_dma_transfer(const struct msif_device *dev,
			     const uint16_t *program, uint32_t program_size,
			     uint16_t control, uint8_t cmd, uint32_t sector,
			     uint32_t count, const void *buff)
{
	const uint32_t max = dev->dma_desc_count * MSIF_DMA_DESC_SECTORS;
	const uint8_t *ptr = buff;

	while (count) {
		const uint32_t n = min(count, max);
		const int ret = msif_seq_transfer(dev, program, program_size,
						  control, cmd, sector, n, ptr);

		if (ret)
			return ret;
		sector += n;
		count -= n;
		ptr += n * MSIF_SECTOR_SIZE;
	}

	return MSIF_OK;
}

int msif_set_dma_descriptors(struct msif_device *dev,
			     struct msif_dma_desc *desc, uint32_t count)
{
	if (desc && (!count || (uintptr_t)desc % MSIF_DMA_ALIGN))
		return MSIF_ERROR_ARGUMENT;

	dev->dma_desc = desc;
	dev->dma_desc_count = desc ? min(count, MSIF_DMA_MAX_DESCRIPTORS) : 0;

	return MSIF_OK;
}

void msif_set_dma(struct msif_device *dev, bool enabled)
{
	dev->dma = enabled;
}

int msif_read_sectors(const struct msif_device *dev, uint32_t sector,
		      uint32_t count, void *buff)
{
	uint8_t *ptr = buff;

	if (count == 0)
		return MSIF_OK;
	if (!msif_sectors_valid(sector, count, buff))
		return MSIF_ERROR_ARGUMENT;

	if (msif_use_dma(dev, buff)) {
		return msif_dma_transfer(dev, msif_seq_read_program,
					 ARRAY_SIZE(msif_seq_read_program),
					 MSIF_SEQ_CONTROL_READ,
					 MSPRO_CMD_READ_DATA, sector, count,
					 buff);
	}

	for (uint32_t i = 0; i < count; i++) {
		const int ret = msif_read_sector(sector + i,
						 ptr + i * MSIF_SECTOR_SIZE);

		if (ret)
			return ret;
	}

	return MSIF_OK;
}

/* MSIF_ERROR_WRITE_PROTECTED when the card status says so */
static int ms_check_writable(void)
{
	bool write_protected;
	const int ret = ms_get_write_protected(&write_protected);

	if (ret)
		return ret;

	return write_protected ? MSIF_ERROR_WRITE_PROTECTED : MSIF_OK;
}

int msif_write_sectors(const struct msif_device *dev, uint32_t sector,
		       uint32_t count, const void *buff)
{
	const uint8_t *ptr = buff;
	int ret;

	if (count == 0)
		return MSIF_OK;
	if (!msif_sectors_valid(sector, count, buff))
		return MSIF_ERROR_ARGUMENT;

	ret = ms_check_writable();
	if (ret)
		return ret;

	if (msif_use_dma(dev, buff)) {
		return msif_dma_transfer(dev, msif_seq_write_program,
					 ARRAY_SIZE(msif_seq_write_program),
					 MSIF_SEQ_CONTROL_WRITE,
					 MSPRO_CMD_WRITE_DATA, sector, count,
					 buff);
	}

	for (uint32_t i = 0; i < count; i++) {
		ret = ms_write_long_data(MSPRO_CMD_WRITE_DATA, sector + i,
					 ptr + i * MSIF_SECTOR_SIZE);
		if (ret)
			return ret;
	}

	return MSIF_OK;
}

int msif_write_sector(uint32_t sector, const void *buff)
{
	const int ret = ms_check_writable();

	if (ret)
		return ret;

	return ms_write_long_data(MSPRO_CMD_WRITE_DATA, sector, buff);
}

int msif_read_atrb(uint32_t address, void *buff)
{
	return ms_read_long_data(MSPRO_CMD_READ_ATRB, address, buff);
}

/* SET_CMD of a short data command, then wait until the card wants data */
static int ms_set_short_cmd(uint8_t cmd, uint32_t size)
{
	int ret = ms_set_short_data_size(size);

	if (ret)
		return ret;

	ret = ms_tpc_write(MS_TPC_SET_CMD, &cmd, sizeof(cmd), true);
	if (ret)
		return ret;

	return ms_reg_int_wait(MS_INT_REG_BREQ);
}

int msif_read_short_data(uint8_t cmd, void *buff, uint32_t size)
{
	int ret = ms_set_short_cmd(cmd, size);

	if (ret)
		return ret;

	ret = ms_tpc_read(MS_TPC_READ_SHORT_DATA, buff, size, true);
	if (ret)
		return ret;

	return ms_reg_int_wait(MS_INT_REG_CED);
}

int msif_write_short_data(uint8_t cmd, const void *buff, uint32_t size)
{
	int ret = ms_set_short_cmd(cmd, size);

	if (ret)
		return ret;

	ret = ms_tpc_write(MS_TPC_WRITE_SHORT_DATA, buff, size, true);
	if (ret)
		return ret;

	return ms_reg_int_wait(MS_INT_REG_CED);
}

static void msif_detect_set_state(struct msif_detect *detect,
				  enum msif_detect_state state)
{
	detect->state = state;
	detect->since_us = timer_get_us();
}

void msif_detect_init(struct msif_detect *detect)
{
	/* Forget the inserts and removals from before */
	pervasive_msif_clear_interrupt();
	detect->inserts = 0;
	msif_detect_set_state(detect, pervasive_msif_card_inserted()
					      ? MSIF_CARD_INSERTED
					      : MSIF_CARD_EMPTY);
}

void msif_detect_poll(struct msif_detect *detect)
{
	const uint32_t pending = pervasive_msif_clear_interrupt();
	const bool present = pervasive_msif_card_inserted();

	switch (detect->state) {
	case MSIF_CARD_EMPTY:
		if (present)
			msif_detect_set_state(detect, MSIF_CARD_DEBOUNCE);
		break;
	case MSIF_CARD_DEBOUNCE:
		if (!present) {
			msif_detect_set_state(detect, MSIF_CARD_EMPTY);
		} else if (timer_get_us() - detect->since_us >=
			   MSIF_DETECT_DEBOUNCE_MS * 1000) {
			detect->inserts++;
			msif_detect_set_state(detect, MSIF_CARD_INSERTED);
		}
		break;
	case MSIF_CARD_INSERTED:
		if (!present || (pending & PERVASIVE_MSIF_CARD_REMOVED))
			msif_detect_set_state(detect, MSIF_CARD_EMPTY);
		break;
	}
}
