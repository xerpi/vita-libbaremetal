/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include "dsi.h"
#include "pervasive.h"
#include "utils.h"
#include "timer.h"

#define DSI0_BASE ((void *)0xE5050000)
#define DSI1_BASE ((void *)0xE5060000)

/* Two frames of the slowest mode, 1080p at 24 Hz */
#define DSI_STOP_TIMEOUT_US 100000

/*
 * Timing generator. It counts lines from 1 to V_TOTAL and in each line link clocks
 * from 1 to H_TOTAL. A word can be written at any time, the new value is used from
 * the next frame on. The formats of the words:
 *   two clocks: 31:16 and 15:0
 *   two lines: 28:16 and 12:0
 *   a position: line 28:16, clock 15:0
 */
#define DSI_REG_CONTROL	     0x000 /* DSI_START_*, 0 stops after the frame */
#define DSI_START_NOW	     1
#define DSI_START_WITH_OTHER 2 /* With the next frame of the other head */
/* Values from 3 on do not start the head */
#define DSI_REG_VIDEO_MODE   0x004
#define DSI_VIDEO_MODE_PROGRESSIVE  0
#define DSI_VIDEO_MODE_INTERLACED   3 /* 1 does the same, 2 is progressive */
#define DSI_VIDEO_MODE_PHASE_ADJUST BIT(8) /* Even lines use the ADJUST words */
#define DSI_REG_H_TOTAL		    0x008  /* Clocks of a line, 15:0 */
#define DSI_REG_V_TOTAL		    0x00C  /* Lines: frame, first field */
/* What the counters start with: the line in 28:16, the clock in 15:0 */
#define DSI_REG_H_START		    0x010
#define DSI_REG_H_ACTIVE	    0x014 /* Two clocks: start, end */
#define DSI_REG_H_ACTIVE_ADJUST	    0x018
#define DSI_REG_V_ACTIVE	    0x01C /* Two lines: start, end */
#define DSI_REG_V_ACTIVE_EVEN 0x020 /* The second field, like all EVEN words */
#define DSI_REG_H_SYNC	      0x024 /* Two clocks: end, start */
/* The start is a clock of the line in front */
#define DSI_REG_H_SYNC_ADJUST 0x028
#define DSI_REG_V_START	      0x02C /* Position of the vertical sync */
#define DSI_REG_V_SYNC	      0x030 /* Position of its end */
#define DSI_REG_V_SYNC_EVEN   0x034
#define DSI_REG_V_SYNC_EVEN_END	   0x038
/* The output runs without it too */
#define DSI_REG_TIMING_ENABLE	   0x03C
#define DSI_TIMING_ENABLE_ON	   1
/*
 * Two lines: second field, first field. The IFTU of the head starts to fetch the
 * picture there and takes the bank that is selected then. It raises no interrupt.
 */
#define DSI_REG_LINE_INTERRUPT	   0x040
/* Not 0 while the video program has words waiting, this is not their number */
#define DSI_REG_PENDING		   0x048
#define DSI_PENDING_MASK	   GENMASK(3, 0)
#define DSI_REG_POSITION	   0x04C /* Where the scan is, read only */
#define DSI_POSITION_LINE(v)	   (((v) >> 16) & 0x1FFF)
#define DSI_POSITION_CLOCK(v)	   ((v) & 0x1FFF)
#define DSI_POSITION_SECOND_FIELD  BIT(30)
#define DSI_POSITION_ACTIVE	   BIT(31)
/*
 * A bit comes up at the position in its word below, also while it is not enabled,
 * and stays until a 1 is written to it. Interrupt 213 is DSI0, 210 is DSI1.
 */
#define DSI_REG_INTERRUPT_STATUS   0x050
#define DSI_REG_INTERRUPT_ENABLE   0x054
#define DSI_INTERRUPT_EXTRA	   BIT(0) /* EXTRA_CONTROL */
#define DSI_INTERRUPT_FRAME	   BIT(1) /* FIELD_START */
#define DSI_INTERRUPT_ACTIVE	   BIT(2) /* ACTIVE_START */
#define DSI_INTERRUPT_FIELD	   BIT(3) /* FIELD_CONTROL */
#define DSI_INTERRUPT_FIELD_EVEN   BIT(4) /* FIELD_CONTROL_EVEN */
/* Positions. The EVEN ones only count in the second field, the others in the first */
#define DSI_REG_FIELD_START	   0x05C
#define DSI_REG_ACTIVE_START	   0x060
#define DSI_REG_FIELD_START_EVEN   0x064
#define DSI_REG_ACTIVE_START_EVEN  0x068
/* Positions with a DSI_EVENT_* mode, a line of either field */
#define DSI_REG_EXTRA_CONTROL	   0x058 /* 0 after a reset, not used */
#define DSI_REG_FIELD_CONTROL	   0x06C
#define DSI_REG_FIELD_CONTROL_EVEN 0x070
#define DSI_EVENT_MODE_MASK	   GENMASK(31, 30)
#define DSI_EVENT_EVERY_LINE	   (0U << 30) /* At the clock, any line */
#define DSI_EVENT_ONCE		(1U << 30) /* Once a frame, at the position */
#define DSI_EVENT_EVERY_N_LINES (2U << 30) /* N is in the line field */
#define DSI_EVENT_NEVER		(3U << 30)
/*
 * Three numbers of 3 bits each. Only the 30 bit modes on three lanes need them, a
 * 24 bit picture is the same with every value.
 */
#define DSI_REG_PHASE_ADJUST_0	0x074
#define DSI_REG_PHASE_ADJUST_1	0x078
#define DSI_PHASE_ADJUST_2_MASK GENMASK(10, 8)
#define DSI_PHASE_ADJUST_1_MASK GENMASK(6, 4)
#define DSI_PHASE_ADJUST_0_MASK GENMASK(2, 0)

/*
 * The first bad access to this port: a word below 0x400 or from 0xA00 on that does
 * not exist, or a write to a read only one. It raises no interrupt and no abort.
 */
#define DSI_REG_BUS_ERROR_ADDRESS   0x200 /* Physical */
#define DSI_REG_BUS_ERROR_ATTRIBUTE 0x204 /* Write 0 to wait for a new one */
#define DSI_BUS_ERROR_NO_REGISTER   BIT(0)
#define DSI_BUS_ERROR_NOT_ALLOWED   BIT(2)
#define DSI_BUS_ERROR_WRITE	    BIT(8)
#define DSI_BUS_ERROR_READ	    BIT(9)
#define DSI_BUS_ERROR_MASTER_MASK   GENMASK(21, 16) /* 1 to 4 are the CPUs */
/*
 * A second interrupt of FIELD_START and FIELD_START_EVEN, a short pulse that needs no
 * acknowledge. Bits 7:0 are its length in link clocks, 10 after a reset, 0 is off. The
 * interrupt has to be edge triggered. 212 is DSI0, 209 is DSI1.
 */
#define DSI_REG_FIELD_PULSE_LENGTH  0x300

/*
 * DSI-TX status and configuration (TC358768 DSI-TX block). The enable and halt words
 * are read only here, they are written with DSI_PROG_CFG_* words.
 */
#define DSI_REG_DSI_CONTROL	   0x40C /* DSI_CONTROL_* */
#define DSI_REG_DSI_STATUS	   0x410
#define DSI_STATUS_HALTED	   BIT(0)
#define DSI_STATUS_RX_NOT_EMPTY	   BIT(5) /* DSICMD_RXFIFO has 8 words */
#define DSI_STATUS_RX_ALMOST_EMPTY BIT(6) /* Less than 2 words in it */
#define DSI_STATUS_RX_ALMOST_FULL  BIT(7) /* Less than 3 free */
#define DSI_STATUS_RX_ACTIVE	   BIT(8)
#define DSI_STATUS_TX_ACTIVE	   BIT(9)
#define DSI_STATUS_READY	   BIT(20) /* A command program may start */
#define DSI_REG_DSI_INT		   0x414   /* Cleared with DSI_INT_CLR */
/* The same bits but 19 and the signal, one line per port: 211 (DSI0), 208 (DSI1) */
#define DSI_REG_DSI_INT_ENA	   0x418
#define DSI_INT_ACK_ERROR	   BIT(0) /* The panel reported an error */
#define DSI_INT_RX_ERROR	   BIT(1)
#define DSI_INT_ERROR		   BIT(2) /* See DSI_ERR */
#define DSI_INT_HALTED		   BIT(3) /* Also set by PROGRAM_RESET */
/*
 * The queue of the video program: its last word is taken out, and 4 words or less are left.
 * LOW does not come with a program of 4 words or less. The words of a repeat stay in the queue
 * until its last turn, so a video program that repeats for good sets no EMPTY.
 */
#define DSI_INT_VIDEO_QUEUE_EMPTY  BIT(4)
#define DSI_INT_VIDEO_QUEUE_LOW	   BIT(5)
#define DSI_INT_RX_NOT_EMPTY	BIT(8) /* The first word of a reply is there */
/* A read left less than 2 words in the reply FIFO, or it was reset with more in it */
#define DSI_INT_RX_ALMOST_EMPTY BIT(9)
#define DSI_INT_RX_ALMOST_FULL	BIT(10)
#define DSI_INT_UNK_11		BIT(11)
#define DSI_INT_REPLY_DONE	BIT(12) /* The whole reply is there */
#define DSI_INT_ENA_SIGNAL	BIT(13) /* Enable of DSI_INT_SIGNAL_MASK */
/* The same for the queue of the command program */
#define DSI_INT_COMMAND_QUEUE_EMPTY BIT(14)
#define DSI_INT_COMMAND_QUEUE_LOW   BIT(15)
#define DSI_INT_ACK		    BIT(18) /* The panel sent an acknowledge */
/* Bits 7:0 of a DSI_PROG_SIGNAL word */
#define DSI_INT_SIGNAL_MASK	    GENMASK(31, 24)
#define DSI_REG_DSICMD_RXFIFO	    0x430 /* Replies, first byte in bits 7:0 */
/* What a panel says in an acknowledge and error report, bits as in MIPI DSI */
#define DSI_REG_DSI_ACKERR	    0x434 /* A read clears it */
#define DSI_REG_DSI_ACKERR_INTENA   0x438
#define DSI_REG_DSI_ACKERR_HALT	    0x43C
#define DSI_ACKERR_SOT		    BIT(0)
#define DSI_ACKERR_SOT_SYNC	    BIT(1)
#define DSI_ACKERR_EOT_SYNC	    BIT(2)
#define DSI_ACKERR_ESCAPE	    BIT(3)
#define DSI_ACKERR_LP_SYNC	    BIT(4)
#define DSI_ACKERR_TIMEOUT	    BIT(5)
#define DSI_ACKERR_FALSE_CONTROL    BIT(6)
#define DSI_ACKERR_CONTENTION	    BIT(7)
#define DSI_ACKERR_ECC_SINGLE	    BIT(8)
#define DSI_ACKERR_ECC_MULTI	    BIT(9)
#define DSI_ACKERR_CHECKSUM	    BIT(10)
#define DSI_ACKERR_DATA_TYPE	    BIT(11)
#define DSI_ACKERR_CHANNEL	    BIT(12)
#define DSI_ACKERR_LENGTH	    BIT(13)
#define DSI_ACKERR_PROTOCOL	    BIT(15)
/* Errors in what was received. Bits 0 to 20 can be enabled, the others are reserved */
#define DSI_REG_DSI_RXERR	    0x440 /* A read clears it */
#define DSI_REG_DSI_RXERR_INTENA    0x444
#define DSI_REG_DSI_RXERR_HALT	    0x448
#define DSI_RXERR_ESCAPE	    BIT(3)
#define DSI_RXERR_LP_SYNC	    BIT(4)
#define DSI_RXERR_FALSE_CONTROL	    BIT(6)
/* The TC358768 specification also has the two ECC bits the other way round */
#define DSI_RXERR_ECC_MULTI	    BIT(8)
#define DSI_RXERR_ECC_SINGLE	    BIT(9)
#define DSI_RXERR_CHECKSUM	    BIT(10)
#define DSI_RXERR_DATA_TYPE	    BIT(11)
#define DSI_RXERR_INCOMPLETE	    BIT(13)
#define DSI_RXERR_FIFO_OVERFLOW	    BIT(17)
#define DSI_RXERR_RX_TIMEOUT   BIT(19) /* The panel kept the bus too long */
#define DSI_RXERR_TURN_TIMEOUT BIT(20) /* No answer to a turnaround */
#define DSI_REG_DSI_ERR	       0x44C   /* A read clears it */
#define DSI_REG_DSI_ERR_INTENA 0x450
#define DSI_REG_DSI_ERR_HALT   0x454
#define DSI_ERR_CONTENTION     BIT(0)
#define DSI_ERR_HS_TX_BREAK    BIT(1) /* No data in the middle of a packet */
#define DSI_ERR_HS_TX_TIMEOUT  BIT(2)
#define DSI_ERR_QUEUE_FULL     BIT(3)
#define DSI_ERR_QUEUE_UNKNOWN  BIT(4) /* Unknown program word */
#define DSI_ERR_TEARING	       BIT(5) /* No tearing effect trigger came */
#define DSI_ERR_RX_EMPTY       BIT(6) /* Read of the empty DSICMD_RXFIFO */
#define DSI_ERR_SYNC_TIMEOUT   BIT(7)
#define DSI_ERR_WORD_COUNT     BIT(8)
#define DSI_ERR_INTERNAL       BIT(9)
#define DSI_ERR_UNK_10	       BIT(10) /* Can be enabled too */
/* Counts the bytes of the long packets but the null and blanking ones, 24 bits */
#define DSI_REG_LONG_BYTES     0x45C

/* Program engine */
/* Configuration words, also the video program queue */
#define DSI_REG_DSI_CONFW	    0x500
#define DSI_REG_DSI_RESET	    0x504
#define DSI_RESET_MODULE	    BIT(0) /* Stops the packets for good */
/* Clears bits 7:0 of CONTROL, DSI_INT and LONG_BYTES, packets go on in low power */
#define DSI_RESET_CONFIG	    BIT(1)
/* Drop the words in a queue. The video program that runs stops for good */
#define DSI_RESET_VIDEO_QUEUE	    BIT(2)
#define DSI_RESET_COMMAND_QUEUE	    BIT(3)
#define DSI_RESET_RX_FIFO	    BIT(4)
#define DSI_REG_VIDEO_PROGRAM_START 0x508
#define DSI_REG_DSI_INT_CLR	    0x50C
#define DSI_REG_COMMAND_PROGRAM	    0x510
#define DSI_REG_PROGRAM_RESET	    0x514
#define DSI_REG_DSI_START	    0x518
#define DSI_REG_COMMAND_MODE	    0x51C

/* TC358768 DSI_START: bit 0 supplies the DSI-TX clock */
#define DSI_DSI_START_ON    1
/*
 * Set once the video program is in the queue, words that come after it are ignored.
 * For a command program it is set too: wait for DSI_STATUS_READY, write the words to
 * COMMAND_PROGRAM, then write 0 to go back to the video program.
 */
#define DSI_COMMAND_MODE_ON 1

/* Written to run the video program, and to drop the queued program words */
#define DSI_VIDEO_PROGRAM_RUN 0xFFFFFFFF
#define DSI_PROGRAM_RESET_ALL 0xFFFFFFFF

/*
 * D-PHY (TC358768 PPI block, at +0x600). The times of the words from 0x810 to 0x830
 * as measured, in link clocks. Two of them are a byte on a lane.
 */
#define DSI_REG_STARTCNTRL     0x804
/* Starts the PPI-TX, no picture without it. Does nothing on a port that runs */
#define DSI_STARTCNTRL_START   1
#define DSI_REG_PHY_STATUS     0x808 /* Read only, 1 once it is started */
#define DSI_REG_LINEINITCNT    0x810 /* n */
#define DSI_REG_LPTXTIMECNT    0x814 /* n + 1, half of a bit in low power */
/* 15:8 zero, 2 * n. 7:0 prepare, n. Only when the clock lane stops */
#define DSI_REG_TCLK_HEADERCNT 0x818
#define DSI_REG_TCLK_TRAILCNT  0x81C /* 2 * n, the same */
/* 15:8 zero, 2 * n. 7:0 prepare, no change up to 32, 64 stops the port */
#define DSI_REG_THS_HEADERCNT  0x820
#define DSI_REG_TWAKEUP	       0x824 /* n * (LPTXTIMECNT + 1), out of ULPS */
#define DSI_REG_TCLK_POSTCNT   0x828 /* 2 * n, only when the clock lane stops */
#define DSI_REG_THS_TRAILCNT   0x82C /* 2 * n, bits 3:0 */
#define DSI_REG_HSTXVREGCNT    0x830 /* No change from 2 to 127 */
#define DSI_REG_LANE_ENABLE    0x834 /* Only taken while the port is stopped */
#define DSI_LANE_ENABLE(lanes) \
	((1 << ((lanes) + 1)) - 1) /* Clock and data lanes */
#define DSI_REG_CONTINUOUS_CLOCK     0x838
/* TC358768 BTACNTRL1, the times of a bus turnaround */
#define DSI_REG_CLOCK_LANE_TIMING    0x83C
#define DSI_CLOCK_LANE_TXTAGO_MASK   GENMASK(26, 16)
#define DSI_CLOCK_LANE_RXTASURE_MASK GENMASK(10, 0)
/* TC358768 TXOPTIONCNTRL: the clock lane stays in high speed between packets */
#define DSI_CONTINUOUS_CLOCK_OFF     0
#define DSI_CONTINUOUS_CLOCK_ON	     1
/*
 * Purpose unknown, a running picture does not change with them: 0x840 to 0x84C
 * (read only, 2), 0x880 to 0x88C, 0x8A0 to 0x8AC and 0x8C0 to 0x8CC (0x1000, bits
 * 0x83FF), 0x8E0, 0x8E4 (0x55), 0x934 (0x40, bits 0x71) and 0x938 (bits 0x3).
 */

/* D-PHY lanes (TC358768 D-PHY block, at +0x800), the clock lane first */
#define DSI_REG_LANE_CONFIG(n) (0x900 + (n) * 4)
#define DSI_LANE_CONFIG_MASK   0x3
#define DSI_LANE_CONFIG_REV1   0x2 /* Set on SoC revision 1 and later */
#define DSI_REG_LANE_POWER(n)  (0x940 + (n) * 4)
#define DSI_LANE_POWER_ON      0x200
#define DSI_LANE_POWER_OFF     0x1

/*
 * Program words, written to DSI_CONFW (the video program) or COMMAND_PROGRAM.
 * REPEAT(words, count) runs the (words + 1) words behind it (count + 1) times. A repeat
 * inside of it counts as one word, together with what it repeats. A count of 0xFFFF
 * repeats forever, that is how the video program does every frame.
 */
#define DSI_PROG_REPEAT(words, count) \
	(0x04000000 | ((words) << 16) | ((count) & 0xFFFF))
#define DSI_PROG_REPEAT_FOREVER(words) DSI_PROG_REPEAT(words, 0xFFFF)
/* Wait for the tearing effect trigger of a panel. Not tried with one */
#define DSI_PROG_WAIT_TEARING	       0x08000000
#define DSI_PROG_END		       0x0C000000
/* Set the bits in DSI_INT_SIGNAL_MASK when the program gets here */
#define DSI_PROG_SIGNAL(bits)	       (0x18000000 | ((bits) & 0xFF))
#define DSI_PROG_SHORT(header)	       (0x10000000 | ((header) & 0xFFFFFF))
/* Wait for any one of the events, or until all of them come at the same clock */
#define DSI_PROG_WAIT(events)	       (0x28000000 | (events))
#define DSI_PROG_WAIT_ALL(events)      DSI_PROG_WAIT(DSI_WAIT_ALL | (events))
/*
 * Low power commands (TC358768 DSI_LPCMD). lanes: bit 0 the clock lane, bits 4:1 the
 * data lanes, only for the first two commands.
 */
#define DSI_PROG_LP(lanes, command)    (0x30000000 | (lanes) << 3 | (command))
#define DSI_LP_ENTER_ULPS	       0
#define DSI_LP_ENTER_STOP	       1
#define DSI_LP_RESET_TRIGGER	       2
#define DSI_LP_BUS_TURNAROUND	       3 /* Let the panel answer */
#define DSI_PROG_LONG(type, bytes) \
	(0x40000000 | (((bytes) & 0xFFFF) << 8) | ((type) & 0xFF))
#define DSI_PROG_CFG_WRITE(addr, data) \
	(0x80000000 | (((addr) & 0x1F) << 24) | ((data) & 0xFFFFFF))
#define DSI_PROG_CFG_SET(addr, data) \
	(0xA0000000 | (((addr) & 0x1F) << 24) | ((data) & 0xFFFFFF))
#define DSI_PROG_CFG_CLEAR(addr, data) \
	(0xC0000000 | (((addr) & 0x1F) << 24) | ((data) & 0xFFFFFF))

/* Wait events of the timing generator */
#define DSI_WAIT_HSYNC_START  0x000001
#define DSI_WAIT_HSYNC_END    0x000002
#define DSI_WAIT_VSYNC_START  0x000004
#define DSI_WAIT_VSYNC_END    0x000008
#define DSI_WAIT_ACTIVE_START 0x000010
#define DSI_WAIT_ALL	      0x800000 /* Not an event, see DSI_PROG_WAIT_ALL */

/* MIPI DSI data types and virtual channel */
#define DSI_DT_VSYNC_START	0x01
#define DSI_DT_VSYNC_END	0x11
#define DSI_DT_HSYNC_START	0x21
#define DSI_DT_HSYNC_END	0x31
#define DSI_DT_BLANKING		0x19
#define DSI_DT_PIXELS_RGB101010 0x29
#define DSI_DT_PIXELS_RGB666	0x2E /* In 3 bytes, the port converts */
#define DSI_DT_PIXELS_RGB888	0x3E
/* The ones of a command program, the library has none */
#define DSI_DT_GENERIC_WRITE_0	0x03 /* 0x13 and 0x23 with 1 and 2 bytes */
#define DSI_DT_GENERIC_READ_0	0x04 /* 0x14 and 0x24 with 1 and 2 bytes */
#define DSI_DT_DCS_WRITE_0	0x05
#define DSI_DT_DCS_WRITE_1	0x15
#define DSI_DT_DCS_READ		0x06
#define DSI_DT_MAX_RETURN_SIZE	0x37
#define DSI_VC(channel)		(((channel) & 3) << 6)

/* Indirect registers of the configuration words, at 0x400 + addr * 4 */
#define DSI_CFG_CONTROL	      0x03
#define DSI_CFG_INT_ENA	      0x06
#define DSI_CFG_ACKERR_INTENA 0x0E
#define DSI_CFG_ACKERR_HALT   0x0F
#define DSI_CFG_RXERR_INTENA  0x11
#define DSI_CFG_RXERR_HALT    0x12
#define DSI_CFG_ERR_INTENA    0x14
#define DSI_CFG_ERR_HALT      0x15

/* DSI_CONTROL */
#define DSI_CONTROL_EOT_DISABLE BIT(0) /* No end of transmission packet */
#define DSI_CONTROL_NOL(lanes)	((((lanes) - 1) & 3) << 1)
#define DSI_CONTROL_HS_CLOCK_CONTINUOUS BIT(5)
#define DSI_CONTROL_CRC_DISABLE		BIT(6)
#define DSI_CONTROL_TX_HS		BIT(7) /* Else low power */
#define DSI_CONTROL_ECC_DISABLE		BIT(8)
#define DSI_CONTROL_CONTENTION_DISABLE	BIT(9)
#define DSI_CONTROL_HSTX_TO_EN		BIT(10)
#define DSI_CONTROL_LPRX_TO_EN		BIT(11)
/* 65536 link clocks. Without it a turnaround with no answer never ends */
#define DSI_CONTROL_TA_TO_EN		BIT(12)
#define DSI_CONTROL_PR_TO_EN		BIT(13)

#define DSI_CONTROL_PANEL_VIDEO (DSI_CONTROL_TX_HS | DSI_CONTROL_NOL(2))
#define DSI_CONTROL_HDMI_VIDEO(lanes)                          \
	(DSI_CONTROL_TX_HS | DSI_CONTROL_HS_CLOCK_CONTINUOUS | \
	 DSI_CONTROL_NOL(lanes))

#define DSI_PIXEL_SIZE 24

/*
 * The timing generator words pack two values: two 13-bit line numbers, a
 * line number and a count of transmitter clocks, or two clock counts.
 */
#define DSI_LINES(hi, lo) ((((hi) << 16) & 0x1FFF0000) | ((lo) & 0x1FFF))
#define DSI_LINE_CLOCKS(line, clocks) \
	((((line) << 16) & 0x1FFF0000) | ((clocks) & 0xFFFF))
#define DSI_CLOCKS(hi, lo) (((hi) << 16) | ((lo) & 0xFFFF))

/*
 * The D-PHY timing of a link rate, written to 0x810..0x830. These are the
 * PPI timing registers of the TC358768 (0x210..0x230).
 */
struct dsi_phy_timing {
	uint32_t lineinitcnt;
	uint32_t lptxtimecnt;
	uint32_t tclk_headercnt;
	uint32_t tclk_trailcnt;
	uint32_t ths_headercnt;
	uint32_t twakeup;
	uint32_t tclk_postcnt;
	uint32_t ths_trailcnt;
	uint32_t hstxvregcnt;
};

enum dsi_mode_flags : uint32_t {
	/* Send the front porch as a blanking packet */
	DSI_MODE_HFP_BLANKING = BIT(0),
	/* Send the sync width as a blanking packet */
	DSI_MODE_HSW_BLANKING = BIT(1),
	/* Send the back porch as a blanking packet */
	DSI_MODE_HBP_BLANKING = BIT(2),
	/* The active width is two pixels narrower */
	DSI_MODE_NARROW = BIT(3),
	/* Head 0 drives the LCD output instead of the OLED one */
	DSI_MODE_LCD = BIT(4),
};

struct dsi_mode {
	enum dsi_mode_flags flags;
	uint32_t pixelclock_24bpp;
	const struct dsi_phy_timing *phy_24bpp;
	uint32_t pixelclock_30bpp;
	const struct dsi_phy_timing *phy_30bpp;
	uint32_t htotal;
	uint32_t vtotal;
	uint32_t interlaced;
	uint32_t hfp;
	uint32_t hsw;
	uint32_t hbp;
	uint32_t vfp;
	uint32_t vsw;
	uint32_t vbp;
};

struct dsi_vic_mode {
	uint32_t vic;
	const struct dsi_mode *mode;
};

/* clang-format off */
/* The OLED modes take rev0, dsi_mode_phy() swaps in rev1 on later SoCs */
static const struct dsi_phy_timing dsi_phy_oled_rev0  = {0x2BCF, 6, 0xF05,  1, 0x806, 0x4906, 0x16, 3, 0x20};
static const struct dsi_phy_timing dsi_phy_oled_rev1  = {0x2BCF, 6, 0x1007, 1, 0x808, 0x4906, 0x16, 3, 0x20};
static const struct dsi_phy_timing dsi_phy_lcd        = {0x2BCF, 6, 0x1108, 1, 0x809, 0x4906, 0x65, 3, 0x20};
static const struct dsi_phy_timing dsi_phy_720p_alt   = {0x33E0, 7, 0x150A, 2, 0x40B, 0x40CA, 8,    4, 0x20};
static const struct dsi_phy_timing dsi_phy_480p_24bpp = {0x1519, 3, 0x703,  3, 3,     0x34BD, 7,    0, 0x20};
static const struct dsi_phy_timing dsi_phy_60hz_24bpp = {0x39F5, 7, 0x1507, 5, 0x507, 0x4871, 0xB,  0, 0x20};
static const struct dsi_phy_timing dsi_phy_50hz_24bpp = {0x3A03, 7, 0x1507, 5, 0x507, 0x4884, 0xB,  0, 0x20};
static const struct dsi_phy_timing dsi_phy_480p_30bpp = {0x1A60, 3, 0xB03,  3, 3,     0x41EC, 7,    0, 0x20};
static const struct dsi_phy_timing dsi_phy_60hz_30bpp = {0x4876, 9, 0x1F09, 5, 0x709, 0x4871, 0xB,  1, 0x20};
static const struct dsi_phy_timing dsi_phy_50hz_30bpp = {0x488A, 9, 0x1F09, 5, 0x709, 0x4890, 0xB,  1, 0x20};

#define HFP	DSI_MODE_HFP_BLANKING
#define HSW	DSI_MODE_HSW_BLANKING
#define HBP	DSI_MODE_HBP_BLANKING
#define NARROW	DSI_MODE_NARROW
#define LCD	DSI_MODE_LCD

/*                                                  flags                   pixelclk24   phy_24bpp            pixelclk30   phy_30bpp            htotal vtotal intl hfp  hsw  hbp  vfp vsw vbp */
static const struct dsi_mode dsi_mode_oled_60hz  = {HFP | HBP,                2'243'100, &dsi_phy_oled_rev0,  0,         nullptr,             1050,  594,   0,   20,  66,  4,   4,  4,  42}; /* 960x544 */
static const struct dsi_mode dsi_mode_oled_50hz  = {HFP | HBP,                2'243'100, &dsi_phy_oled_rev0,  0,         nullptr,             1250,  594,   0,   20,  266, 4,   4,  4,  46}; /* 960x540 */
static const struct dsi_mode dsi_mode_oled_48hz  = {HFP | HBP,                2'243'100, &dsi_phy_oled_rev0,  0,         nullptr,             1375,  567,   0,   20,  391, 4,   4,  4,  15}; /* 960x544 */
static const struct dsi_mode dsi_mode_lcd_60hz   = {LCD | HBP,                2'356'363, &dsi_phy_lcd,        0,         nullptr,             1120,  585,   0,   136, 4,   20,  4,  4,  33}; /* 960x544 */
static const struct dsi_mode dsi_mode_720p60_alt = {HFP | HSW | HBP | NARROW, 2'653'427, &dsi_phy_720p_alt,   0,         nullptr,             1428,  775,   0,   114, 8,   24,  4,  4,  47}; /* 1280x720, alternate timing */
static const struct dsi_mode dsi_mode_480p60     = {HFP,                      1'080'000, &dsi_phy_480p_24bpp, 1'350'000, &dsi_phy_480p_30bpp, 858,   525,   0,   16,  62,  60,  9,  6,  30}; /* 720x480 (VIC 2/3) */
static const struct dsi_mode dsi_mode_480p60_526 = {HFP,                      1'080'000, &dsi_phy_480p_24bpp, 1'350'000, &dsi_phy_480p_30bpp, 858,   526,   0,   16,  62,  60,  10, 6,  30}; /* 720x480, 526 lines */
static const struct dsi_mode dsi_mode_576p50     = {HFP,                      1'080'000, &dsi_phy_480p_24bpp, 1'350'000, &dsi_phy_480p_30bpp, 864,   625,   0,   12,  64,  68,  5,  5,  39}; /* 720x576 (VIC 17/18) */
static const struct dsi_mode dsi_mode_576p50_626 = {HFP,                      1'080'000, &dsi_phy_480p_24bpp, 1'350'000, &dsi_phy_480p_30bpp, 864,   626,   0,   12,  64,  68,  6,  5,  40}; /* 720x575, 626 lines */
static const struct dsi_mode dsi_mode_1080i60    = {0,                        2'967'033, &dsi_phy_60hz_24bpp, 3'708'791, &dsi_phy_60hz_30bpp, 2200,  1125,  1,   88,  44,  148, 2,  5,  16}; /* 1920x1080i (VIC 5) */
static const struct dsi_mode dsi_mode_1080i50    = {0,                        2'970'000, &dsi_phy_50hz_24bpp, 3'712'500, &dsi_phy_50hz_30bpp, 2640,  1125,  1,   528, 44,  148, 2,  5,  16}; /* 1920x1080i (VIC 20) */
static const struct dsi_mode dsi_mode_720p60     = {0,                        2'967'033, &dsi_phy_60hz_24bpp, 3'708'791, &dsi_phy_60hz_30bpp, 1650,  750,   0,   110, 40,  220, 5,  5,  20}; /* 1280x720 (VIC 4) */
static const struct dsi_mode dsi_mode_720p50     = {0,                        2'970'000, &dsi_phy_50hz_24bpp, 3'712'500, &dsi_phy_50hz_30bpp, 1980,  750,   0,   440, 40,  220, 5,  5,  20}; /* 1280x720 (VIC 19) */
static const struct dsi_mode dsi_mode_1080p30    = {0,                        2'967'033, &dsi_phy_60hz_24bpp, 3'708'791, &dsi_phy_60hz_30bpp, 2200,  1125,  0,   88,  44,  148, 4,  5,  36}; /* 1920x1080 (VIC 34) */
static const struct dsi_mode dsi_mode_1080p25    = {0,                        2'970'000, &dsi_phy_50hz_24bpp, 3'712'500, &dsi_phy_50hz_30bpp, 2640,  1125,  0,   528, 44,  148, 4,  5,  36}; /* 1920x1080 (VIC 33) */
static const struct dsi_mode dsi_mode_1080p24    = {0,                        2'967'033, &dsi_phy_60hz_24bpp, 3'708'791, &dsi_phy_60hz_30bpp, 2750,  1125,  0,   638, 44,  148, 4,  5,  36}; /* 1920x1080 (VIC 32) */

#undef HFP
#undef HSW
#undef HBP
#undef NARROW
#undef LCD

static const struct dsi_vic_mode dsi_vic_modes[] = {
	{DSI_VIC_OLED_60HZ,  &dsi_mode_oled_60hz},
	{DSI_VIC_OLED_50HZ,  &dsi_mode_oled_50hz},
	{DSI_VIC_OLED_48HZ,  &dsi_mode_oled_48hz},
	{DSI_VIC_LCD_60HZ,   &dsi_mode_lcd_60hz},
	{DSI_VIC_720P60_ALT, &dsi_mode_720p60_alt},
	{DSI_VIC_480P60,     &dsi_mode_480p60},
	{DSI_VIC_480P60_526, &dsi_mode_480p60_526},
	{DSI_VIC_576P50,     &dsi_mode_576p50},
	{DSI_VIC_576P50_626, &dsi_mode_576p50_626},
	{DSI_VIC_1080I60,    &dsi_mode_1080i60},
	{DSI_VIC_1080I50,    &dsi_mode_1080i50},
	{DSI_VIC_720P60,     &dsi_mode_720p60},
	{DSI_VIC_720P50,     &dsi_mode_720p50},
	{DSI_VIC_1080P30,    &dsi_mode_1080p30},
	{DSI_VIC_1080P25,    &dsi_mode_1080p25},
	{DSI_VIC_1080P24,    &dsi_mode_1080p24},
};
/* clang-format on */

static const int dsi_lanes_for_head[] = { [DSI_HEAD_0] = 2, [DSI_HEAD_1] = 3 };

/* The fixed horizontal timing of the 30 bit three-lane modes */
static const struct {
	uint32_t vtotal;
	uint32_t h_active;
	uint32_t h_active_adjust;
	uint32_t h_sync;
	uint32_t h_sync_adjust;
	uint32_t phase_adjust_0;
	uint32_t phase_adjust_1;
} dsi_30bpp_3lane_timings[] = {
	{ 525, 0x130083A, 0x131083A, 0x9A0001, 0x9B0861, 0x440, 4 }, /* 480p */
	{ 750, 0x28A0F0B, 0x2890F0B, 0x640001, 0x63101D, 0, 0x444 }, /* 720p */
};

static void *const dsi_bases[] = {
	[DSI_HEAD_0] = DSI0_BASE,
	[DSI_HEAD_1] = DSI1_BASE,
};

/*
 * What the head drives. Head 0: 0 for the OLED, 1 for the LCD. Head 1: always 2, the HDMI
 * chip. 1 would be the program with fixed blanking packets, which nothing uses.
 */
static int dsi_output_for_head(enum dsi_head head, const struct dsi_mode *mode)
{
	if (head == DSI_HEAD_0)
		return mode->flags & DSI_MODE_LCD ? 1 : 0;
	return 2;
}

static const struct dsi_mode *dsi_get_mode_for_vic(uint32_t vic)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(dsi_vic_modes); i++)
		if (dsi_vic_modes[i].vic == vic)
			return dsi_vic_modes[i].mode;

	return nullptr;
}

static int dsi_soc_rev1_or_later(void)
{
	return (pervasive_get_soc_revision() & PERVASIVE_SOC_REVISION_MASK) >=
	       PERVASIVE_SOC_REVISION_1;
}

/* The PHY timing of a mode, the OLED one depends on the SoC revision */
static const struct dsi_phy_timing *dsi_mode_phy(const struct dsi_mode *mode,
						 uint32_t pixel_size)
{
	const struct dsi_phy_timing *phy =
		pixel_size == 24 ? mode->phy_24bpp : mode->phy_30bpp;

	if (phy == &dsi_phy_oled_rev0 && dsi_soc_rev1_or_later())
		return &dsi_phy_oled_rev1;
	return phy;
}

static void dsi_set_lane_config_rev1(void *base, int lane)
{
	clrsetbits32(base + DSI_REG_LANE_CONFIG(lane), DSI_LANE_CONFIG_MASK,
		     DSI_LANE_CONFIG_REV1);
}

/* Head 0: the panel video program. */
static uint32_t dsi_build_panel_program(uint32_t *program,
					const struct dsi_mode *mode, int output)
{
	uint32_t *p = program;
	const uint32_t blank =
		DSI_PROG_LONG(DSI_DT_BLANKING, output == 0 ? 0xB40 : 0xB78);
	const uint32_t width = mode->htotal - (mode->hfp + mode->hsw);

	*p++ = DSI_PROG_REPEAT_FOREVER(7);
	*p++ = DSI_PROG_CFG_SET(DSI_CFG_CONTROL, DSI_CONTROL_PANEL_VIDEO);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_VSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_VSYNC_START);
	*p++ = blank;

	/* Vertical sync and back porch */
	*p++ = DSI_PROG_REPEAT(2, mode->vsw + mode->vbp - 2);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = blank;

	/* Active lines */
	*p++ = DSI_PROG_REPEAT(3, mode->vtotal - 1 - mode->vsw - mode->vbp -
					  mode->vfp);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = DSI_PROG_LONG(DSI_DT_BLANKING, mode->hbp * 3 - 10);
	*p++ = DSI_PROG_LONG(DSI_DT_PIXELS_RGB888, (width - mode->hbp) * 3);

	/* Front porch */
	*p++ = DSI_PROG_REPEAT(2, mode->vfp - 1);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = blank;

	*p++ = DSI_PROG_END;

	return p - program;
}

/* The configuration word of the HDMI video programs, by lane count. */
static uint32_t dsi_hdmi_video_control(int lanes)
{
	if (lanes == 3) {
		return DSI_PROG_CFG_SET(DSI_CFG_CONTROL,
					DSI_CONTROL_HDMI_VIDEO(3));
	}
	return DSI_PROG_CFG_SET(DSI_CFG_CONTROL, DSI_CONTROL_HDMI_VIDEO(2));
}

/* Head 1, output 1: a program with fixed blanking packets. */
static uint32_t dsi_build_fixed_program(uint32_t *program,
					const struct dsi_mode *mode, int lanes)
{
	uint32_t *p = program;
	uint32_t width = mode->htotal - (mode->hfp + mode->hsw + mode->hbp);
	uint32_t pixels;

	if (mode->flags & DSI_MODE_NARROW)
		width -= 2;

	pixels = DSI_PROG_LONG(DSI_DT_PIXELS_RGB888, width * 3);

	*p++ = DSI_PROG_REPEAT_FOREVER(14);
	*p++ = dsi_hdmi_video_control(lanes);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_VSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_VSYNC_START);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);

	/* Vertical sync and back porch */
	*p++ = DSI_PROG_REPEAT(1, mode->vbp + mode->vsw - 3);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);

	/* Active lines */
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = DSI_PROG_LONG(DSI_DT_BLANKING, 0x56);
	*p++ = pixels;
	*p++ = DSI_PROG_LONG(DSI_DT_BLANKING, 0x150);
	*p++ = DSI_PROG_REPEAT(3, mode->vtotal - 2 - mode->vsw - mode->vbp -
					  mode->vfp);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = DSI_PROG_LONG(DSI_DT_BLANKING, 0x56);
	*p++ = pixels;
	*p++ = DSI_PROG_LONG(DSI_DT_BLANKING, 0x150);

	/* Front porch */
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = DSI_PROG_REPEAT(1, mode->vfp - 2);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);

	*p++ = DSI_PROG_END;

	return p - program;
}

/*
 * A horizontal blanking period: a blanking packet of the given size when the
 * mode flag asks for one, otherwise a wait for the given event.
 */
static uint32_t dsi_blank(int use_packet, uint32_t bytes, uint32_t wait,
			  uint32_t vc)
{
	if (use_packet)
		return DSI_PROG_LONG(DSI_DT_BLANKING | vc, bytes);
	return DSI_PROG_WAIT(wait);
}

/* The pixel stream packet of one line. */
static uint32_t dsi_pixels(uint32_t width, uint32_t pixel_size, uint32_t vc)
{
	if (pixel_size == 24)
		return DSI_PROG_LONG(DSI_DT_PIXELS_RGB888 | vc, width * 3);
	return DSI_PROG_LONG(DSI_DT_PIXELS_RGB101010 | vc, width * 30 / 8);
}

/* Head 1: a progressive HDMI video program. */
static uint32_t dsi_build_progressive_program(uint32_t *program,
					      const struct dsi_mode *mode,
					      int lanes, uint32_t pixel_size)
{
	uint32_t *p = program;
	const uint32_t flags = mode->flags;
	const uint32_t width =
		mode->htotal - (mode->hfp + mode->hsw + mode->hbp);
	const uint32_t lines =
		mode->vtotal - (mode->vfp + mode->vsw + mode->vbp);
	const uint32_t hfp =
		dsi_blank(1, (mode->hfp * pixel_size >> 3) - 12, 0, 0);
	const uint32_t hsw = dsi_blank(flags & DSI_MODE_HSW_BLANKING,
				       (mode->hsw * pixel_size >> 3) - 10,
				       DSI_WAIT_HSYNC_END, 0);
	const uint32_t hbp = dsi_blank(flags & DSI_MODE_HBP_BLANKING,
				       (mode->hbp * pixel_size >> 3) - 10,
				       DSI_WAIT_ACTIVE_START, 0);
	const uint32_t pixels = dsi_pixels(width, pixel_size, 0);

	*p++ = DSI_PROG_REPEAT_FOREVER((flags & DSI_MODE_HFP_BLANKING) ? 23
								       : 13);
	*p++ = dsi_hdmi_video_control(lanes);

	/* Vertical sync */
	*p++ = DSI_PROG_WAIT(DSI_WAIT_VSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_VSYNC_START);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);
	*p++ = DSI_PROG_REPEAT(3, mode->vsw - 2);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);

	/* Back porch */
	*p++ = DSI_PROG_WAIT(DSI_WAIT_VSYNC_END);
	*p++ = DSI_PROG_SHORT(DSI_DT_VSYNC_END);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);
	*p++ = DSI_PROG_REPEAT(3, mode->vbp - 2);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);

	/* Active lines and front porch */
	if (flags & DSI_MODE_HFP_BLANKING) {
		*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
		*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
		*p++ = hsw;
		*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);
		*p++ = hbp;
		*p++ = pixels;
		*p++ = hfp;
		*p++ = DSI_PROG_REPEAT(5, lines - 2);
		*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
		*p++ = hsw;
		*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);
		*p++ = hbp;
		*p++ = pixels;
		*p++ = hfp;
		*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
		*p++ = hsw;
		*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);
		*p++ = DSI_PROG_REPEAT(3, mode->vfp - 2);
	} else {
		*p++ = DSI_PROG_REPEAT(5, lines - 1);
		*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
		*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
		*p++ = hsw;
		*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);
		*p++ = hbp;
		*p++ = pixels;
		*p++ = DSI_PROG_REPEAT(3, mode->vfp - 1);
	}
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END);

	*p++ = DSI_PROG_END;

	return p - program;
}

/*
 * Head 1: an interlaced HDMI video program, both fields. The video is sent on
 * virtual channel 2, the vertical sync of the second field on channel 3.
 */
static uint32_t dsi_build_interlaced_program(uint32_t *program,
					     const struct dsi_mode *mode,
					     int lanes, uint32_t pixel_size)
{
	const uint32_t vc = DSI_VC(2);
	const uint32_t vc_field2 = DSI_VC(3);
	uint32_t *p = program;
	const uint32_t flags = mode->flags;
	const uint32_t width =
		mode->htotal - (mode->hfp + mode->hsw + mode->hbp);
	const uint32_t lines =
		(mode->vtotal + 1 - 2 * (mode->vsw + mode->vfp + mode->vbp)) >>
		1;
	const uint32_t hsw = dsi_blank(flags & DSI_MODE_HSW_BLANKING,
				       (mode->hsw * pixel_size >> 3) - 10,
				       DSI_WAIT_HSYNC_END, vc);
	const uint32_t hbp = dsi_blank(flags & DSI_MODE_HBP_BLANKING,
				       (mode->hbp * pixel_size >> 3) - 10,
				       DSI_WAIT_ACTIVE_START, vc);
	const uint32_t pixels = dsi_pixels(width, pixel_size, vc);
	const uint32_t active = DSI_PROG_REPEAT(5, lines - 1);

	*p++ = DSI_PROG_REPEAT_FOREVER(21);
	*p++ = dsi_hdmi_video_control(lanes);

	/* First field: vertical sync */
	*p++ = DSI_PROG_WAIT_ALL(DSI_WAIT_VSYNC_START | DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_VSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);
	*p++ = DSI_PROG_REPEAT(3, mode->vsw - 2);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);

	/* First field: back porch */
	*p++ = DSI_PROG_WAIT(DSI_WAIT_VSYNC_END);
	*p++ = DSI_PROG_SHORT(DSI_DT_VSYNC_END | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);
	*p++ = DSI_PROG_REPEAT(3, mode->vbp - 3);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);

	/* First field: active lines */
	*p++ = active;
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);
	*p++ = hbp;
	*p++ = pixels;

	/* First field: front porch */
	*p++ = DSI_PROG_REPEAT(3, mode->vfp);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);

	/* Second field: vertical sync */
	*p++ = DSI_PROG_WAIT(DSI_WAIT_VSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_VSYNC_START | vc_field2);
	*p++ = DSI_PROG_REPEAT(3, mode->vsw - 1);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);

	/* Second field: back porch */
	*p++ = DSI_PROG_WAIT(DSI_WAIT_VSYNC_END);
	*p++ = DSI_PROG_SHORT(DSI_DT_VSYNC_END | vc_field2);
	*p++ = DSI_PROG_REPEAT(3, mode->vbp - 2);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);

	/* Second field: active lines */
	*p++ = active;
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);
	*p++ = hbp;
	*p++ = pixels;

	/* Second field: front porch */
	*p++ = DSI_PROG_REPEAT(3, mode->vfp - 1);
	*p++ = DSI_PROG_WAIT(DSI_WAIT_HSYNC_START);
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_START | vc);
	*p++ = hsw;
	*p++ = DSI_PROG_SHORT(DSI_DT_HSYNC_END | vc);

	*p++ = DSI_PROG_END;

	return p - program;
}

/*
 * The CONTROL value of a start mode. 1 starts with the frames of head 0 and 2 with
 * the ones of head 1, so for that head itself they start at once, like any value
 * outside of 1 to 4. 3 and 4 do not start the head.
 */
static const uint32_t dsi_start_mode_controls[] = {
	DSI_START_WITH_OTHER,
	DSI_START_WITH_OTHER,
	3,
	4,
};

static uint32_t dsi_start_mode_control(enum dsi_head head, uint32_t start_mode)
{
	if ((start_mode == 1 && head == DSI_HEAD_0) ||
	    (start_mode == 2 && head == DSI_HEAD_1) || start_mode - 1 > 3) {
		return DSI_START_NOW;
	}

	return dsi_start_mode_controls[start_mode - 1];
}

int dsi_get_vic_resolution(uint32_t vic, uint32_t *width, uint32_t *height)
{
	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);
	if (!mode)
		return -1;

	if (width) {
		*width = mode->htotal - (mode->hbp + mode->hfp) - mode->hsw;
		if (mode->flags & DSI_MODE_NARROW)
			*width -= 2;
	}

	if (height) {
		if (mode->interlaced == 1) {
			*height = mode->vtotal + 1 -
				  2 * (mode->vfp + mode->vsw + mode->vbp);
		} else {
			*height = mode->vtotal - (mode->vbp + mode->vsw) -
				  mode->vfp;
		}
	}

	return 0;
}

int dsi_get_vic_pixel_clock(uint32_t vic, uint32_t bpp, uint32_t *pixelclock)
{
	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);
	if (!mode)
		return -1;

	if (pixelclock) {
		if (bpp == 24)
			*pixelclock = mode->pixelclock_24bpp;
		else
			*pixelclock = mode->pixelclock_30bpp;
	}

	return 0;
}

int dsi_get_vic_timing(uint32_t vic, struct dsi_timing *timing)
{
	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);
	if (!mode)
		return -1;

	timing->htotal = mode->htotal;
	timing->vtotal = mode->vtotal;
	timing->interlaced = mode->interlaced == 1;
	timing->hfp = mode->hfp;
	timing->hsw = mode->hsw;
	timing->hbp = mode->hbp;
	timing->vfp = mode->vfp;
	timing->vsw = mode->vsw;
	timing->vbp = mode->vbp;

	return 0;
}

static void dsi_start_master_mode(enum dsi_head head,
				  const struct dsi_mode *mode)
{
	constexpr uint32_t pixel_size = DSI_PIXEL_SIZE;

	uint32_t program[64];
	uint32_t program_length;
	const struct dsi_phy_timing *phy;
	void *base = dsi_bases[head];
	const int lanes = dsi_lanes_for_head[head];
	const int output = dsi_output_for_head(head, mode);
	uint32_t i;

	pervasive_dsi_control_clear(head);

	write32(0, base + DSI_REG_INTERRUPT_ENABLE);
	write32(DSI_DSI_START_ON, base + DSI_REG_DSI_START);

	if (dsi_soc_rev1_or_later()) {
		dsi_set_lane_config_rev1(base, 0);
		dsi_set_lane_config_rev1(base, 1);
		dsi_set_lane_config_rev1(base, 2);
		if (lanes == 3)
			dsi_set_lane_config_rev1(base, 3);
	}

	write32(DSI_LANE_POWER_ON, base + DSI_REG_LANE_POWER(0));
	write32(DSI_LANE_POWER_ON, base + DSI_REG_LANE_POWER(1));
	write32(DSI_LANE_POWER_ON, base + DSI_REG_LANE_POWER(2));
	if (lanes == 3)
		write32(DSI_LANE_POWER_ON, base + DSI_REG_LANE_POWER(3));

	phy = dsi_mode_phy(mode, pixel_size);

	if (phy) {
		write32(phy->lineinitcnt, base + DSI_REG_LINEINITCNT);
		write32(phy->lptxtimecnt, base + DSI_REG_LPTXTIMECNT);
		write32(phy->tclk_headercnt, base + DSI_REG_TCLK_HEADERCNT);
		write32(phy->tclk_trailcnt, base + DSI_REG_TCLK_TRAILCNT);
		write32(phy->ths_headercnt, base + DSI_REG_THS_HEADERCNT);
		write32(phy->twakeup, base + DSI_REG_TWAKEUP);
		write32(phy->tclk_postcnt, base + DSI_REG_TCLK_POSTCNT);
		write32(phy->ths_trailcnt, base + DSI_REG_THS_TRAILCNT);
		write32(phy->hstxvregcnt, base + DSI_REG_HSTXVREGCNT);
		write32(phy->lptxtimecnt | (phy->lptxtimecnt << 16),
			base + DSI_REG_CLOCK_LANE_TIMING);
	}

	if (head == DSI_HEAD_1) {
		write32(DSI_LANE_ENABLE(3), base + DSI_REG_LANE_ENABLE);
		write32(DSI_CONTINUOUS_CLOCK_OFF,
			base + DSI_REG_CONTINUOUS_CLOCK);
		write32(DSI_STARTCNTRL_START, base + DSI_REG_STARTCNTRL);
		write32(DSI_PROGRAM_RESET_ALL, base + DSI_REG_PROGRAM_RESET);

		if (output == 1) {
			program_length =
				dsi_build_fixed_program(program, mode, lanes);
		} else if (mode->interlaced == 0) {
			program_length = dsi_build_progressive_program(
				program, mode, lanes, pixel_size);
		} else {
			program_length = dsi_build_interlaced_program(
				program, mode, lanes, pixel_size);
		}
	} else {
		write32(DSI_LANE_ENABLE(2), base + DSI_REG_LANE_ENABLE);
		write32(DSI_CONTINUOUS_CLOCK_OFF,
			base + DSI_REG_CONTINUOUS_CLOCK);
		write32(DSI_STARTCNTRL_START, base + DSI_REG_STARTCNTRL);
		write32(DSI_PROGRAM_RESET_ALL, base + DSI_REG_PROGRAM_RESET);

		program_length = dsi_build_panel_program(program, mode, output);
	}

	for (i = 0; i < program_length; i++)
		write32(program[i], base + DSI_REG_DSI_CONFW);

	write32(DSI_COMMAND_MODE_ON, base + DSI_REG_COMMAND_MODE);
}

int dsi_start_master(enum dsi_head head, uint32_t vic)
{
	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);

	if (!mode)
		return -1;

	dsi_start_master_mode(head, mode);
	return 0;
}

void dsi_stop_master(enum dsi_head head)
{
	void *base = dsi_bases[head];
	const int lanes = dsi_lanes_for_head[head];

	/*
	 * The queue only drains once the output stops, within a frame. A head
	 * reset with words still queued takes all of its registers off the bus.
	 */
	write32(0, base + DSI_REG_CONTROL);
	POLL_UNTIL_US((read32(base + DSI_REG_PENDING) & DSI_PENDING_MASK) == 0,
		      DSI_STOP_TIMEOUT_US);

	write32(DSI_PROGRAM_RESET_ALL, base + DSI_REG_PROGRAM_RESET);
	write32(DSI_LANE_POWER_OFF, base + DSI_REG_LANE_POWER(0));
	write32(DSI_LANE_POWER_OFF, base + DSI_REG_LANE_POWER(1));
	write32(DSI_LANE_POWER_OFF, base + DSI_REG_LANE_POWER(2));
	if (lanes == 3)
		write32(DSI_LANE_POWER_OFF, base + DSI_REG_LANE_POWER(3));
	write32(0, base + DSI_REG_LANE_ENABLE);
	write32(DSI_STARTCNTRL_START, base + DSI_REG_STARTCNTRL);
	dsb();

	pervasive_dsi_control_set(head);
}

static void dsi_start_display_mode(enum dsi_head head,
				   const struct dsi_mode *mode,
				   uint32_t start_mode)
{
	constexpr uint32_t pixel_size = DSI_PIXEL_SIZE;

	void *base = dsi_bases[head];
	const int lanes = dsi_lanes_for_head[head];
	const uint32_t htotal = mode->htotal;
	const uint32_t vtotal = mode->vtotal;
	const uint32_t vfp = mode->vfp;
	const uint32_t vsw = mode->vsw;
	const uint32_t hblank = mode->hsw + mode->hbp;
	const uint32_t vblank = mode->vsw + mode->vbp;
	uint32_t width = htotal - hblank - mode->hfp;
	const uint32_t field = (vtotal + 1) >> 1;
	uint32_t clocks_per_pixel;
	uint32_t htotal_clocks;
	uint32_t hhalf_clocks;
	const int interlaced = mode->interlaced == 1;
	int i;

	if (mode->flags & DSI_MODE_NARROW)
		width -= 2;

	if (lanes == 2)
		clocks_per_pixel = 6;
	else if (pixel_size == 24)
		clocks_per_pixel = 4;
	else
		clocks_per_pixel = 5;

	htotal_clocks = htotal * clocks_per_pixel >> 1;
	hhalf_clocks = htotal * clocks_per_pixel >> 2;

	write32(interlaced ? DSI_VIDEO_MODE_INTERLACED
			   : DSI_VIDEO_MODE_PROGRESSIVE,
		base + DSI_REG_VIDEO_MODE);
	write32(htotal_clocks, base + DSI_REG_H_TOTAL);
	write32(interlaced ? DSI_LINES(vtotal, field) : vtotal,
		base + DSI_REG_V_TOTAL);
	write32(DSI_CLOCKS(1, 1), base + DSI_REG_H_START);
	write32(DSI_CLOCKS(hblank * clocks_per_pixel >> 1,
			   ((width + hblank) * clocks_per_pixel >> 1) + 1),
		base + DSI_REG_H_ACTIVE);
	if (interlaced) {
		write32(DSI_LINES(vblank - 1, field - vfp),
			base + DSI_REG_V_ACTIVE);
		write32(DSI_LINES(vblank + ((vtotal - 1) >> 1),
				  vtotal + 1 - vfp),
			base + DSI_REG_V_ACTIVE_EVEN);
	} else {
		write32(DSI_LINES(vblank, vtotal + 1 - vfp),
			base + DSI_REG_V_ACTIVE);
	}
	write32(DSI_CLOCKS(mode->hsw * clocks_per_pixel >> 1, 1),
		base + DSI_REG_H_SYNC);
	write32(DSI_LINE_CLOCKS(1, 1), base + DSI_REG_V_START);
	write32(DSI_LINE_CLOCKS(vsw, htotal_clocks), base + DSI_REG_V_SYNC);
	if (interlaced) {
		write32(DSI_LINE_CLOCKS(field, hhalf_clocks + 1),
			base + DSI_REG_V_SYNC_EVEN);
		write32(DSI_LINE_CLOCKS(vsw + field, hhalf_clocks),
			base + DSI_REG_V_SYNC_EVEN_END);
	}

	if (lanes == 3 && pixel_size == 30) {
		for (i = 0; i < ARRAY_SIZE(dsi_30bpp_3lane_timings); i++) {
			if (dsi_30bpp_3lane_timings[i].vtotal != vtotal)
				continue;

			write32(dsi_30bpp_3lane_timings[i].h_active,
				base + DSI_REG_H_ACTIVE);
			write32(dsi_30bpp_3lane_timings[i].h_active_adjust,
				base + DSI_REG_H_ACTIVE_ADJUST);
			write32(dsi_30bpp_3lane_timings[i].h_sync,
				base + DSI_REG_H_SYNC);
			write32(dsi_30bpp_3lane_timings[i].h_sync_adjust,
				base + DSI_REG_H_SYNC_ADJUST);
			write32(dsi_30bpp_3lane_timings[i].phase_adjust_0,
				base + DSI_REG_PHASE_ADJUST_0);
			write32(dsi_30bpp_3lane_timings[i].phase_adjust_1,
				base + DSI_REG_PHASE_ADJUST_1);
			write32(read32(base + DSI_REG_VIDEO_MODE) |
					DSI_VIDEO_MODE_PHASE_ADJUST,
				base + DSI_REG_VIDEO_MODE);
			break;
		}
	}

	write32(DSI_TIMING_ENABLE_ON, base + DSI_REG_TIMING_ENABLE);
	write32(DSI_LINES(field + vblank - 8, vblank - 8),
		base + DSI_REG_LINE_INTERRUPT);

	if (interlaced) {
		write32(DSI_LINE_CLOCKS(field, 1), base + DSI_REG_FIELD_START);
		write32(DSI_LINE_CLOCKS(vblank - 1, 1),
			base + DSI_REG_ACTIVE_START);
		write32(DSI_LINE_CLOCKS((vtotal + 1) >> 2, 1) | DSI_EVENT_ONCE,
			base + DSI_REG_FIELD_CONTROL);
		write32(DSI_LINE_CLOCKS(vtotal, 1),
			base + DSI_REG_FIELD_START_EVEN);
		write32(DSI_LINE_CLOCKS(vblank + ((vtotal - 1) >> 1), 1),
			base + DSI_REG_ACTIVE_START_EVEN);
		write32(DSI_LINE_CLOCKS(((vtotal + 1) * 3) >> 2, 1) |
				DSI_EVENT_ONCE,
			base + DSI_REG_FIELD_CONTROL_EVEN);
	} else {
		write32(DSI_LINE_CLOCKS(1, 1), base + DSI_REG_FIELD_START);
		write32(DSI_LINE_CLOCKS(vblank, 1),
			base + DSI_REG_ACTIVE_START);
		write32(DSI_LINE_CLOCKS(vblank + (vtotal >> 1), 1) |
				DSI_EVENT_ONCE,
			base + DSI_REG_FIELD_CONTROL);
		write32(0, base + DSI_REG_FIELD_CONTROL_EVEN);
	}

	write32(read32(base + DSI_REG_INTERRUPT_STATUS),
		base + DSI_REG_INTERRUPT_STATUS);
	write32(DSI_INTERRUPT_FRAME, base + DSI_REG_INTERRUPT_ENABLE);
	write32(head ? DSI_CONTINUOUS_CLOCK_ON : DSI_CONTINUOUS_CLOCK_OFF,
		base + DSI_REG_CONTINUOUS_CLOCK);
	write32(DSI_VIDEO_PROGRAM_RUN, base + DSI_REG_VIDEO_PROGRAM_START);
	write32(dsi_start_mode_control(head, start_mode),
		base + DSI_REG_CONTROL);

	dmb();
}

int dsi_start_display(enum dsi_head head, uint32_t vic, uint32_t start_mode)
{
	const struct dsi_mode *mode = dsi_get_mode_for_vic(vic);

	if (!mode)
		return -1;

	dsi_start_display_mode(head, mode, start_mode);
	return 0;
}

void dsi_clear_frame_interrupt(enum dsi_head head)
{
	write32(DSI_INTERRUPT_FRAME,
		dsi_bases[head] + DSI_REG_INTERRUPT_STATUS);
}

bool dsi_frame_interrupt_pending(enum dsi_head head)
{
	return read32(dsi_bases[head] + DSI_REG_INTERRUPT_STATUS) &
	       DSI_INTERRUPT_FRAME;
}

void dsi_get_position(enum dsi_head head, struct dsi_position *position)
{
	const uint32_t val = read32(dsi_bases[head] + DSI_REG_POSITION);

	position->line = DSI_POSITION_LINE(val);
	position->clock = DSI_POSITION_CLOCK(val);
	position->active = val & DSI_POSITION_ACTIVE;
	position->second_field = val & DSI_POSITION_SECOND_FIELD;
}
