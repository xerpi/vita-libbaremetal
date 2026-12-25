/* SPDX-License-Identifier: MIT */
#include "hdmi.h"
#include "cec.h"
#include "libc.h"
#include "utils.h"
#include "i2c.h"
#include "gpio.h"
#include "pervasive.h"
#include "syscon.h"
#include "timer.h"

#define HDMI_I2C_ADDR 0x7A

/* Configurable addresses */
#define HDMI_I2C_CEC_ADDR    0x7C
#define HDMI_I2C_PACKET_ADDR 0x70
#define HDMI_I2C_EDID_ADDR   0x7E

/* What the TV is told the source is */
#define HDMI_SPD_DEFAULT_VENDOR	 "SCEI"
#define HDMI_SPD_DEFAULT_PRODUCT "PS TV BM"

/* How long to wait for the TV to answer the HDCP handshake */
#define HDMI_BKSV_TIMEOUT_US 1000000

/* How long the HDCP authentication may take once the TV answered */
#define HDMI_HDCP_AUTH_TIMEOUT_US 5000000

/* HDCP handshakes before hdmi_connect() falls back to plain frames */
#define HDMI_HDCP_ATTEMPTS 3

/* How often hdmi_hotplug_poll() checks that the frames are still encrypted */
#define HDMI_HDCP_CHECK_US 1000000

/* Connects in a row hdmi_hotplug_poll() tries while HDCP keeps failing */
#define HDMI_HDCP_RETRIES 3

/* How long to wait for the TV to load the TMDS lines and the PLL to lock */
#define HDMI_LINK_TIMEOUT_US 2000000

/*
 * A TV still locking onto the link takes part in the HDCP handshake but
 * fails the link check two seconds later. 700 ms is enough on the TVs
 * tested on hardware, starting right after the PLL locks is not.
 */
#define HDMI_LINK_SETTLE_MS 700

/*
 * How long the hot plug line has to stay low to count as an unplug. HDMI 1.4
 * asks a sink to hold it low at least 100 ms, shorter pulses ask the source
 * to read the EDID again and leave the link up.
 */
#define HDMI_HPD_LOW_US 100000

/* How long an EDID read may take, as in the Linux adv7511 driver */
#define HDMI_EDID_TIMEOUT_US 200000

/*
 * The CEC timings count a 750 kHz tick. The frame times on hardware match a
 * 6.75 MHz CEC clock, divided as in the Linux adv7511 driver.
 */
#define HDMI_CEC_CLOCK_HZ      6750000
#define HDMI_CEC_CLOCK_DIV     (HDMI_CEC_CLOCK_HZ / 750000 - 1)
/* Clock regeneration for 48 kHz, what HDMI 1.4 recommends for most pixel clocks */
#define HDMI_AUDIO_N_48000     6144
/* Retransmissions of a frame the destination did not acknowledge */
#define HDMI_CEC_TX_RETRIES    2
/* A 16 byte frame and its retransmissions take about 1.3 s */
#define HDMI_CEC_TX_TIMEOUT_US 2000000

/*
 * ADV7533 Main registers. The names are the ones of the Linux adv7511 driver, the
 * two chips share this map.
 */
#define ADV7533_REG_CHIP_REVISION    0x00 /* 0x14 on the PS TV */
/* Audio clock regeneration, 20 bits each, the highest first */
#define ADV7533_REG_AUDIO_N(x)	     (0x01 + (x))
#define ADV7533_REG_SPDIF_FREQ	     0x04 /* 7:4 the rate found, SAMPLE_FREQ */
#define ADV7533_REG_CTS_AUTOMATIC(x) (0x05 + (x)) /* 0x04 has the top 4 bits */
#define ADV7533_REG_CTS_MANUAL(x)    (0x07 + (x))
#define ADV7533_REG_AUDIO_SOURCE     0x0A
#define ADV7533_REG_AUDIO_CONFIG     0x0B
#define ADV7533_REG_I2S_CONFIG	     0x0C
#define ADV7533_REG_I2S_WIDTH	     0x0D
#define ADV7533_REG_AUDIO_SUB_SRC(x) (0x0E + (x)) /* Channel map, 4 bytes */
#define ADV7533_REG_AUDIO_CFG(x)     (0x12 + (x)) /* Channel status, 3 bytes */
#define ADV7533_REG_INPUT_ID	     0x15
#define ADV7533_REG_INPUT_CFG1	     0x16
#define ADV7533_REG_VIDEO_CFG	     0x17
/* Colour conversion, 12 coefficients of 13 bits, high byte first */
#define ADV7533_REG_CSC_UPPER(x)     (0x18 + (x) * 2)
#define ADV7533_REG_CSC_LOWER(x)     (0x19 + (x) * 2)
/* Sync and data enable made from a parallel input, not used with DSI */
#define ADV7533_REG_SYNC_DECODER(x)  (0x30 + (x)) /* 5 bytes */
#define ADV7533_REG_DE_GENERATOR(x)  (0x35 + (x)) /* 6 bytes */
#define ADV7533_REG_PIXEL_REPETITION 0x3B
#define ADV7533_REG_VIC_MANUAL	     0x3C /* Sent instead of the one found */
#define ADV7533_REG_VIC_SENT	     0x3D
#define ADV7533_REG_VIC_DETECTED     0x3E /* 7:2 what the chip found, or 0 */
#define ADV7533_REG_AUX_VIC_DETECTED 0x3F
#define ADV7533_REG_PACKET_ENABLE0   0x40
#define ADV7533_REG_POWER	     0x41
#define ADV7533_REG_STATUS	     0x42
#define ADV7533_REG_EDID_I2C_ADDR    0x43
#define ADV7533_REG_PACKET_ENABLE1   0x44
#define ADV7533_REG_PACKET_I2C_ADDR  0x45
#define ADV7533_REG_DSD_ENABLE	     0x46
#define ADV7533_REG_INPUT_CFG2	     0x48
#define ADV7533_REG_DOWN_DITHER	     0x49
#define ADV7533_REG_INFOFRAME_UPDATE 0x4A
#define ADV7533_REG_GC(x)	     (0x4B + (x)) /* 7 bytes */
/* INFOFRAME(x) is data byte x + 1 of a packet, the chip makes the checksums */
#define ADV7533_REG_AVI_INFOFRAME_VERSION    0x52
#define ADV7533_REG_AVI_INFOFRAME_LENGTH     0x53
#define ADV7533_REG_AVI_INFOFRAME_CHECKSUM   0x54
#define ADV7533_REG_AVI_INFOFRAME(x)	     (0x55 + (x))
#define ADV7533_REG_AUDIO_INFOFRAME_VERSION  0x70
#define ADV7533_REG_AUDIO_INFOFRAME_LENGTH   0x71
#define ADV7533_REG_AUDIO_INFOFRAME_CHECKSUM 0x72
#define ADV7533_REG_AUDIO_INFOFRAME(x)	     (0x73 + (x))
#define ADV7533_REG_INT_ENABLE(x)   (0x94 + (x)) /* Bits as in INT(x) */
#define ADV7533_REG_INT(x)	    (0x96 + (x)) /* Write 1 to clear */
#define ADV7533_REG_INPUT_CLK_DIV   0x9D
#define ADV7533_REG_PLL_STATUS	    0x9E
#define ADV7533_REG_HDMI_POWER	    0xA1
#define ADV7533_REG_HDCP_HDMI_CFG   0xAF
#define ADV7533_REG_HDCP_AN(x)	    (0xB0 + (x)) /* 8 bytes */
#define ADV7533_REG_HDCP_STATUS	    0xB8
#define ADV7533_REG_CLOCK_DELAY	    0xBA /* 7:5, of a parallel input */
#define ADV7533_REG_HDCP_BCAPS	    0xBE
#define ADV7533_REG_HDCP_BKSV(x)    (0xBF + (x)) /* 5 bytes */
#define ADV7533_REG_EDID_SEGMENT    0xC4
#define ADV7533_REG_DDC_STATUS	    0xC8
#define ADV7533_REG_EDID_CTRL	    0xC9
#define ADV7533_REG_HDCP_BSTATUS(x) (0xCA + (x)) /* 2 bytes */
#define ADV7533_REG_TIMING_GEN_SEQ  0xD0
#define ADV7533_REG_BLACK_IMAGE	    0xD5
#define ADV7533_REG_POWER2	    0xD6
#define ADV7533_REG_SYNC_ADJUST(x)  (0xD7 + (x)) /* 6 bytes, parallel input */
#define ADV7533_REG_TMDS_CLOCK_INV  0xDE
#define ADV7533_REG_ARC_CTRL	 0xDF /* Bit 0 turns the return channel off */
#define ADV7533_REG_CEC_I2C_ADDR 0xE1
#define ADV7533_REG_CEC_CTRL	 0xE2
#define ADV7533_REG_V1P2	 0xE4
#define ADV7533_REG_CHIP_ID_HIGH 0xF5
#define ADV7533_REG_CHIP_ID_LOW	 0xF6
#define ADV7533_REG_HSYNC_PLACEMENT_MSB 0xFA

/* AUDIO_SOURCE: bits 6:4 the input */
#define ADV7533_AUDIO_SOURCE_MASK  GENMASK(6, 4)
#define ADV7533_AUDIO_SOURCE_I2S   0
#define ADV7533_AUDIO_SOURCE_SPDIF 1
#define ADV7533_AUDIO_SOURCE_DSD   2
#define ADV7533_AUDIO_SOURCE_HBR   3
#define ADV7533_AUDIO_SOURCE_DST   4

#define ADV7533_AUDIO_CONFIG_SPDIF_ENABLE BIT(7)
#define ADV7533_AUDIO_CONFIG_CLOCK_INVERT BIT(6)

#define ADV7533_I2S_FORMAT_MASK	   GENMASK(1, 0)
#define ADV7533_I2S_FORMAT_I2S	   0
#define ADV7533_I2S_FORMAT_RIGHT_J 1
#define ADV7533_I2S_FORMAT_LEFT_J  2
#define ADV7533_I2S_FORMAT_IEC958  3

/* AUDIO_CFG(0) */
#define ADV7533_AUDIO_CFG0_NO_COPYRIGHT BIT(5)
/* AUDIO_CFG(2), the bits of a sample */
#define ADV7533_AUDIO_CFG2_LENGTH_MASK	GENMASK(3, 0)
#define ADV7533_AUDIO_LENGTH_16		0x2
#define ADV7533_AUDIO_LENGTH_18		0x4
#define ADV7533_AUDIO_LENGTH_20		0x3
#define ADV7533_AUDIO_LENGTH_24		0xB

/* INPUT_ID: the rate of I2S audio, and the format of a parallel input */
#define ADV7533_INPUT_ID_SAMPLE_FREQ_MASK GENMASK(7, 4)
#define ADV7533_INPUT_ID_VIDEO_MASK	  GENMASK(3, 0)
#define ADV7533_SAMPLE_FREQ_44100	  0x0
#define ADV7533_SAMPLE_FREQ_48000	  0x2
#define ADV7533_SAMPLE_FREQ_32000	  0x3
#define ADV7533_SAMPLE_FREQ_88200	  0x8
#define ADV7533_SAMPLE_FREQ_96000	  0xA
#define ADV7533_SAMPLE_FREQ_176400	  0xC
#define ADV7533_SAMPLE_FREQ_192000	  0xE

#define ADV7533_INPUT_CFG1_OUTPUT_422	BIT(7)
#define ADV7533_INPUT_CFG1_DEPTH_MASK	GENMASK(5, 4)
#define ADV7533_INPUT_CFG1_STYLE_MASK	GENMASK(3, 2)
#define ADV7533_INPUT_CFG1_OUTPUT_YCBCR BIT(0)

/* Polarity of the sync of a parallel input */
#define ADV7533_VIDEO_CFG_VSYNC_INVERT BIT(6)
#define ADV7533_VIDEO_CFG_HSYNC_INVERT BIT(5)
/* Aspect of the input, picks the VIC of the 480p and 576p modes */
#define ADV7533_VIDEO_CFG_ASPECT_16_9  BIT(1)

/* CSC_UPPER(0) and CSC_UPPER(1), above the coefficient */
#define ADV7533_CSC_ENABLE	     BIT(7)
#define ADV7533_CSC_SCALE_MASK	     GENMASK(6, 5) /* Result times 1, 2 or 4 */
#define ADV7533_CSC_UPDATE_HOLD	     BIT(5) /* In CSC_UPPER(1), 0 takes them */
#define ADV7533_CSC_COEFFICIENT_MASK GENMASK(4, 0)

#define ADV7533_PACKET_ENABLE_GC     BIT(7)
#define ADV7533_PACKET_ENABLE_SPD    BIT(6)
#define ADV7533_PACKET_ENABLE_MPEG   BIT(5)
#define ADV7533_PACKET_ENABLE_ACP    BIT(4)
#define ADV7533_PACKET_ENABLE_ISRC   BIT(3)
#define ADV7533_PACKET_ENABLE_GM     BIT(2)
#define ADV7533_PACKET_ENABLE_SPARE2 BIT(1)
#define ADV7533_PACKET_ENABLE_SPARE1 BIT(0)

/* In PACKET_ENABLE1 */
#define ADV7533_PACKET_ENABLE1_N_CTS	       BIT(6)
#define ADV7533_PACKET_ENABLE1_AUDIO_SAMPLE    BIT(5)
#define ADV7533_PACKET_ENABLE1_AVI_INFOFRAME   BIT(4)
#define ADV7533_PACKET_ENABLE1_AUDIO_INFOFRAME BIT(3)

#define ADV7533_POWER_POWER_DOWN BIT(6)

/* Hold the packets while their bytes are changed */
#define ADV7533_INFOFRAME_UPDATE_AUDIO BIT(5)
/* Frame rates of 30 Hz and less, as in the Linux adv7511 driver */
#define ADV7533_LOW_REFRESH_RATE_MASK  0x0C
#define ADV7533_LOW_REFRESH_RATE_SHIFT 2
#define ADV7533_LOW_REFRESH_RATE_NONE  0
#define ADV7533_LOW_REFRESH_RATE_24HZ  1
#define ADV7533_LOW_REFRESH_RATE_25HZ  2
#define ADV7533_LOW_REFRESH_RATE_30HZ  3

/* A rising edge reads the EDID segment again */
#define ADV7533_EDID_CTRL_REREAD BIT(4)

#define ADV7533_DOWN_DITHER_8BIT 0x00

#define ADV7533_GC_AVMUTE_MASK	0xC0
#define ADV7533_GC_AVMUTE_CLEAR BIT(7)
#define ADV7533_GC_AVMUTE_SET	BIT(6)

#define ADV7533_GC_COLOR_DEPTH_MASK  0x0F
#define ADV7533_GC_COLOR_DEPTH_24BPP 0x04

/* Scan information S1:S0 in AVI_INFOFRAME(0), as in CEA-861 */
#define ADV7533_AVI_INFOFRAME0_SCAN_MASK      GENMASK(1, 0)
#define ADV7533_AVI_INFOFRAME0_SCAN_OVERSCAN  1
#define ADV7533_AVI_INFOFRAME0_SCAN_UNDERSCAN 2

/* Picture aspect M1:M0 and active format R3:R0, as in CEA-861 */
#define ADV7533_AVI_INFOFRAME1_PICTURE_ASPECT_MASK   0x30
#define ADV7533_AVI_INFOFRAME1_PICTURE_ASPECT_SHIFT  4
#define ADV7533_AVI_INFOFRAME1_ACTIVE_ASPECT_MASK    0x0F
#define ADV7533_AVI_INFOFRAME1_ACTIVE_ASPECT_PICTURE 0x08

/* Content is IT, and the quantization range Q1:Q0 */
#define ADV7533_AVI_INFOFRAME2_ITC     BIT(7)
#define ADV7533_AVI_INFOFRAME2_Q_MASK  0x0C
#define ADV7533_AVI_INFOFRAME2_Q_SHIFT 2

/* Content type CN1:CN0: graphics, photo, cinema or game */
#define ADV7533_AVI_INFOFRAME4_CN_MASK GENMASK(5, 4)

/* The frames of a retail PS TV are only seen with both HDCP bits */
#define ADV7533_HDMI_CFG_HDCP_ENABLE	  BIT(7)
#define ADV7533_HDMI_CFG_FRAME_ENCRYPTION BIT(4)
#define ADV7533_HDMI_CFG_MODE_HDMI	  BIT(1) /* Else DVI */

/* On while the frames are encrypted, off after a failed link check */
#define ADV7533_HDCP_STATUS_ENCRYPTED BIT(6)

/*
 * The controller of the EDID and HDCP lines, as in the ADV7511 programming guide.
 * An error stays there after a handshake that worked later.
 */
#define ADV7533_DDC_STATUS_ERROR_MASK GENMASK(7, 4)
#define ADV7533_DDC_ERROR_NONE	      0
#define ADV7533_DDC_ERROR_BKSV	      1 /* Not a valid key */
#define ADV7533_DDC_ERROR_RI	      2 /* The link check failed */
#define ADV7533_DDC_ERROR_PJ	      3
#define ADV7533_DDC_ERROR_I2C	      4
#define ADV7533_DDC_ERROR_TIMEOUT     5
#define ADV7533_DDC_ERROR_CASCADE     6 /* Too many repeaters in a row */
#define ADV7533_DDC_ERROR_HASH	      7
#define ADV7533_DDC_ERROR_DEVICES     8 /* Too many behind a repeater */
#define ADV7533_DDC_STATUS_STATE_MASK GENMASK(3, 0)
#define ADV7533_DDC_STATE_RESET	      0
#define ADV7533_DDC_STATE_EDID	      1
#define ADV7533_DDC_STATE_IDLE	      2
#define ADV7533_DDC_STATE_HDCP_INIT   3
#define ADV7533_DDC_STATE_HDCP	      4 /* HDCP is on */
#define ADV7533_DDC_STATE_REPEATER    5

#define ADV7533_V1P2_ENABLE 0xC0

#define ADV7533_BLACK_IMAGE_ENABLE BIT(0)

#define ADV7533_INT0_HPD		BIT(7)
#define ADV7533_INT0_VSYNC		BIT(5)
#define ADV7533_INT0_AUDIO_FIFO_FULL	BIT(4)
#define ADV7533_INT0_EDID_READY		BIT(2)
#define ADV7533_INT0_HDCP_AUTHENTICATED BIT(1)

/* Linux calls it DDC_ERROR, an EDID read that fails sets it too */
#define ADV7533_INT1_HDCP_ERROR		  BIT(7)
#define ADV7533_INT1_BKSV		  BIT(6)
#define ADV7533_INT1_CEC_TX_READY	  BIT(5)
#define ADV7533_INT1_CEC_TX_ARBIT_LOST	  BIT(4)
#define ADV7533_INT1_CEC_TX_RETRY_TIMEOUT BIT(3)
#define ADV7533_INT1_CEC_RX_READY(x)	  BIT(x)

/* The flags that end a CEC transmission */
#define HDMI_CEC_TX_DONE                                              \
	(ADV7533_INT1_CEC_TX_READY | ADV7533_INT1_CEC_TX_ARBIT_LOST | \
	 ADV7533_INT1_CEC_TX_RETRY_TIMEOUT)

#define ADV7533_CEC_CTRL_POWER_DOWN BIT(0)

#define ADV7533_STATUS_HPD	 BIT(6)
#define ADV7533_STATUS_RX_SENSE	 BIT(5)
#define ADV7533_STATUS_I2S_32BIT BIT(3)

#define ADV7533_PLL_STATUS_LOCKED BIT(4)

/* What counts as a TV that is plugged in */
#define ADV7533_REG_POWER2_HPD_SRC_MASK 0xC0
#define ADV7533_REG_POWER2_HPD_SRC_BOTH 0
#define ADV7533_REG_POWER2_HPD_SRC_HPD	BIT(6)
#define ADV7533_REG_POWER2_HPD_SRC_CEC	BIT(7)
#define ADV7533_REG_POWER2_HPD_SRC_NONE 0xC0 /* Always plugged in */
#define ADV7533_POWER2_TMDS_ENABLE	BIT(4)
#define ADV7533_POWER2_GATE_INPUT_CLOCK BIT(0)

/* CEC engine registers in the CEC map, at 0x70 as in the Linux adv7533 driver */
#define ADV7533_REG_CEC_TX_FRAME(x)   (0x70 + (x))
#define ADV7533_REG_CEC_TX_FRAME_LEN  0x80
#define ADV7533_REG_CEC_TX_ENABLE     0x81
#define ADV7533_REG_CEC_TX_RETRY      0x82
#define ADV7533_REG_CEC_TX_LOW_COUNT  0x84
/* The receive buffers are at adv7533_cec_rx_frame[] */
#define ADV7533_REG_CEC_RX_STATUS     0x96
#define ADV7533_REG_CEC_RX_BUFFERS    0xBA
#define ADV7533_REG_CEC_LOG_ADDR_MASK 0xBB
#define ADV7533_REG_CEC_LOG_ADDR_0_1  0xBC
#define ADV7533_REG_CEC_LOG_ADDR_2    0xBD
#define ADV7533_REG_CEC_CLK_DIV	      0xBE
#define ADV7533_REG_CEC_SOFT_RESET    0xC0

#define ADV7533_CEC_TX_ENABLE		  BIT(0)
#define ADV7533_CEC_TX_RETRY_MASK	  0x70
#define ADV7533_CEC_TX_RETRY_SHIFT	  4
/* Bits[1:0], [3:2] and [5:4] order the full buffers 0 to 2, 1 is the oldest */
#define ADV7533_CEC_RX_STATUS_ORDER(s, x) (((s) >> (2 * (x))) & 3)
/* Use all three buffers, a rising edge on bit x empties buffer x */
#define ADV7533_CEC_RX_BUFFERS_ALL	  BIT(3)
#define ADV7533_CEC_RX_BUFFERS_CLEAR(x)	  BIT(x)
#define ADV7533_CEC_LOG_ADDR_MASK_0	  BIT(4)
#define ADV7533_CEC_LOG_ADDR_MASK_ALL	  0x70
#define ADV7533_CEC_LOG_ADDR_0_MASK	  0x0F
#define ADV7533_CEC_CLK_DIV_SHIFT	  2
#define ADV7533_CEC_POWER_MASK		  0x03
#define ADV7533_CEC_POWER_ON		  0x01
#define ADV7533_CEC_SOFT_RESET		  BIT(0)
#define ADV7533_CEC_RX_BUFFER_COUNT	  3
#define ADV7533_CEC_RX_FRAME_LEN_MASK	  0x1F

/* ADV7533 CEC map, the DSI side of the chip */
#define ADV7533_REG_CEC_HDMI_ENABLE	    0x03
#define ADV7533_REG_CEC_DSI_CLOCK_DIV	    0x16
#define ADV7533_REG_CEC_DSI_LANES	    0x1C
#define ADV7533_REG_CEC_DSI_VIDEO	    0x25 /* 0x12 after a reset */
/* Purpose unknown, belongs to the timing generator */
#define ADV7533_REG_CEC_DSI_UNK_26	    0x26
#define ADV7533_REG_CEC_DSI_INTERNAL_TIMING 0x27
/* 12 bits each: bits 11:4, then bits 3:0 at the top of the next register */
#define ADV7533_REG_CEC_DSI_HTOTAL	    0x28
#define ADV7533_REG_CEC_DSI_HSYNC	    0x2A
#define ADV7533_REG_CEC_DSI_HFP		    0x2C
#define ADV7533_REG_CEC_DSI_HBP		    0x2E
#define ADV7533_REG_CEC_DSI_VTOTAL	    0x30
#define ADV7533_REG_CEC_DSI_VSYNC	    0x32
#define ADV7533_REG_CEC_DSI_VFP		    0x34
#define ADV7533_REG_CEC_DSI_VBP		    0x36
#define ADV7533_REG_CEC_TEST_MODE	    0x55
/* Read only, changes on its own, meaning unknown */
#define ADV7533_REG_CEC_UNK_56		    0x56

#define ADV7533_CEC_HDMI_ENABLE	 0x89
#define ADV7533_CEC_HDMI_DISABLE 0x0B

/* Bits 6:3, see adv7533_clock_div_by_lanes[] */
#define ADV7533_CEC_DSI_CLOCK_DIV_SHIFT 3

#define ADV7533_CEC_DSI_LANES_SHIFT 4 /* Bits 6:4 */

/* The DSI stream is interlaced, needed to detect a 1080i stream */
#define ADV7533_CEC_DSI_VIDEO_INTERLACED BIT(7)

/* The sync comes from the DSI stream when the generator is off */
#define ADV7533_CEC_DSI_INTERNAL_TIMING_DISABLE 0x0B
#define ADV7533_CEC_DSI_INTERNAL_TIMING_ENABLE	0xCB
#define ADV7533_CEC_DSI_INTERNAL_TIMING_RESET	0x8B

/* A test picture, only seen with the internal timing on */
#define ADV7533_CEC_TEST_MODE_ENABLE BIT(7)

/* ADV7533 Packet map, 32 bytes for each packet */
#define ADV7533_PACKET_SPD(x)	 (0x00 + (x))
#define ADV7533_PACKET_MPEG(x)	 (0x20 + (x))
#define ADV7533_PACKET_ACP(x)	 (0x40 + (x))
#define ADV7533_PACKET_ISRC1(x)	 (0x60 + (x))
#define ADV7533_PACKET_ISRC2(x)	 (0x80 + (x))
#define ADV7533_PACKET_GM(x)	 (0xA0 + (x))
#define ADV7533_PACKET_SPARE1(x) (0xC0 + (x))
#define ADV7533_PACKET_SPARE2(x) (0xE0 + (x))

/* SPD infoframe layout, from CEA-861 */
#define HDMI_INFOFRAME_TYPE_SPD 0x83
#define HDMI_SPD_VERSION	0x01
#define HDMI_SPD_LENGTH		25
#define HDMI_INFOFRAME_HEADER	4 /* Type, version, length and checksum */
#define HDMI_SPD_VENDOR_SIZE	8
#define HDMI_SPD_PRODUCT_SIZE	16
#define HDMI_SPD_VENDOR		(HDMI_INFOFRAME_HEADER)
#define HDMI_SPD_PRODUCT	(HDMI_SPD_VENDOR + HDMI_SPD_VENDOR_SIZE)
#define HDMI_SPD_SOURCE		(HDMI_SPD_PRODUCT + HDMI_SPD_PRODUCT_SIZE)
#define HDMI_INFOFRAME_CHECKSUM 3

struct reg_sequence {
	uint8_t reg;
	uint8_t val;
};

/* clang-format off */
/* Register values, as in the Linux adv7533 driver */
static const struct reg_sequence adv7533_fixed_registers[] = {
	{ 0x16, 0x20 },
	{ 0x9a, 0xe0 },
	{ 0xba, 0x70 },
	{ 0xde, 0x82 },
	{ 0xe4, 0x40 },
	{ 0xe5, 0x80 },
};

static const struct reg_sequence adv7533_cec_fixed_registers[] = {
	{ 0x15, 0xd0 },
	{ 0x17, 0xd0 },
	{ 0x24, 0x20 },
	{ 0x57, 0x11 },
	{ 0x05, 0xc8 },
};
/* clang-format on */

/* The frame and length registers of the CEC receive buffers */
static const uint8_t adv7533_cec_rx_frame[ADV7533_CEC_RX_BUFFER_COUNT] = {
	0x85,
	0x97,
	0xA8,
};
static const uint8_t adv7533_cec_rx_frame_len[ADV7533_CEC_RX_BUFFER_COUNT] = {
	0x95,
	0xA7,
	0xB8,
};

/* For 2, 3 and 4 lanes */
static const uint8_t adv7533_clock_div_by_lanes[] = { 6, 4, 3 };

static int hdmi_i2c_write(uint8_t addr, uint8_t reg, uint8_t data)
{
	const uint8_t buffer[2] = { reg, data };

	return i2c_transfer_write(I2C_BUS_HDMI, addr, buffer, sizeof(buffer));
}

/* A register reads as 0 when the chip does not answer */
static uint8_t hdmi_i2c_read(uint8_t addr, uint8_t reg)
{
	uint8_t read_buffer = 0;
	const uint8_t write_buffer = reg;

	if (i2c_transfer_write_read(I2C_BUS_HDMI, addr, &write_buffer,
				    sizeof(write_buffer), &read_buffer,
				    sizeof(read_buffer)) < 0) {
		return 0;
	}

	return read_buffer;
}

/*
 * Does not report a lost write. A chip that stops answering reads as 0, so the
 * link never comes up and hdmi_connect() fails.
 */
static void hdmi_write(uint8_t reg, uint8_t data)
{
	hdmi_i2c_write(HDMI_I2C_ADDR, reg, data);
}

static uint8_t hdmi_read(uint8_t reg)
{
	return hdmi_i2c_read(HDMI_I2C_ADDR, reg);
}

static void hdmi_set_bit(uint8_t reg, uint8_t bit)
{
	uint8_t val;
	val = hdmi_read(reg);
	val |= bit;
	hdmi_write(reg, val);
}

static void hdmi_clr_bit(uint8_t reg, uint8_t bit)
{
	uint8_t val;
	val = hdmi_read(reg);
	val &= ~bit;
	hdmi_write(reg, val);
}

static void hdmi_update_bits(uint8_t reg, uint8_t mask, uint8_t val)
{
	uint8_t data = hdmi_read(reg);
	data &= ~mask;
	data |= val & mask;
	hdmi_write(reg, data);
}

static void hdmi_cec_write(uint8_t reg, uint8_t data)
{
	hdmi_i2c_write(HDMI_I2C_CEC_ADDR, reg, data);
}

static uint8_t hdmi_cec_read(uint8_t reg)
{
	return hdmi_i2c_read(HDMI_I2C_CEC_ADDR, reg);
}

static void hdmi_cec_clr_bit(uint8_t reg, uint8_t bit)
{
	uint8_t val;
	val = hdmi_i2c_read(HDMI_I2C_CEC_ADDR, reg);
	val &= ~bit;
	hdmi_cec_write(reg, val);
}

static void hdmi_cec_update_bits(uint8_t reg, uint8_t mask, uint8_t val)
{
	uint8_t data = hdmi_i2c_read(HDMI_I2C_CEC_ADDR, reg);
	data &= ~mask;
	data |= val & mask;
	hdmi_cec_write(reg, data);
}

static void hdmi_packet_write(uint8_t reg, uint8_t data)
{
	hdmi_i2c_write(HDMI_I2C_PACKET_ADDR, reg, data);
}

int hdmi_init(void)
{
	pervasive_cec_clock_out_set_enabled(true);

	if (syscon_set_hdmi_cdc_hpd(true) < 0)
		return -1;

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_HDMI_BRIDGE,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_port_clear(GPIO_BUS_0, GPIO_PORT_HDMI_BRIDGE);

	if (hdmi_i2c_write(HDMI_I2C_ADDR, ADV7533_REG_CEC_I2C_ADDR,
			   HDMI_I2C_CEC_ADDR) < 0 ||
	    hdmi_i2c_write(HDMI_I2C_ADDR, ADV7533_REG_PACKET_I2C_ADDR,
			   HDMI_I2C_PACKET_ADDR) < 0 ||
	    hdmi_i2c_write(HDMI_I2C_ADDR, ADV7533_REG_EDID_I2C_ADDR,
			   HDMI_I2C_EDID_ADDR) < 0) {
		return -1;
	}

	return 0;
}

int hdmi_get_hpd_state(void)
{
	return !!(hdmi_read(ADV7533_REG_STATUS) & ADV7533_STATUS_HPD);
}

int hdmi_read_edid_block(uint32_t block, uint8_t *buf)
{
	const uint8_t segment = block / 2;
	uint8_t offset;
	bool ready;
	int i;

	/* The chip reads a whole segment of two blocks into its EDID map */
	hdmi_write(ADV7533_REG_INT(0), ADV7533_INT0_EDID_READY);
	if (hdmi_read(ADV7533_REG_EDID_SEGMENT) != segment)
		hdmi_write(ADV7533_REG_EDID_SEGMENT, segment);
	else
		hdmi_set_bit(ADV7533_REG_EDID_CTRL, ADV7533_EDID_CTRL_REREAD);

	ready = POLL_UNTIL_US(hdmi_read(ADV7533_REG_INT(0)) &
				      ADV7533_INT0_EDID_READY,
			      HDMI_EDID_TIMEOUT_US);
	hdmi_clr_bit(ADV7533_REG_EDID_CTRL, ADV7533_EDID_CTRL_REREAD);
	if (!ready)
		return -1;

	/* In two parts, as the Linux driver does for smaller I2C controllers */
	for (i = 0; i < 2; i++) {
		offset = (block % 2) * HDMI_EDID_BLOCK_SIZE +
			 i * HDMI_EDID_BLOCK_SIZE / 2;
		if (i2c_transfer_write_read(I2C_BUS_HDMI, HDMI_I2C_EDID_ADDR,
					    &offset, 1,
					    buf + i * HDMI_EDID_BLOCK_SIZE / 2,
					    HDMI_EDID_BLOCK_SIZE / 2)) {
			return -1;
		}
	}

	return 0;
}

static bool hdmi_hdcp_failed(void)
{
	return hdmi_read(ADV7533_REG_INT(1)) & ADV7533_INT1_HDCP_ERROR;
}

/* The handshake passed and the frames are encrypted */
static bool hdmi_hdcp_running(void)
{
	return (hdmi_read(ADV7533_REG_HDCP_HDMI_CFG) &
		ADV7533_HDMI_CFG_FRAME_ENCRYPTION) &&
	       !hdmi_hdcp_failed();
}

/* Plain frames, and the TV unmuted */
void hdmi_hdcp_stop(void)
{
	hdmi_update_bits(ADV7533_REG_HDCP_HDMI_CFG,
			 ADV7533_HDMI_CFG_HDCP_ENABLE |
				 ADV7533_HDMI_CFG_FRAME_ENCRYPTION,
			 0);
	hdmi_update_bits(ADV7533_REG_GC(0), ADV7533_GC_AVMUTE_MASK,
			 ADV7533_GC_AVMUTE_CLEAR);
}

/* Start the HDCP handshake, hdmi_hdcp_poll() follows it */
static void hdmi_hdcp_begin(struct hdmi_connect *connect)
{
	/* Stop any earlier handshake and clear the flags it left */
	hdmi_update_bits(ADV7533_REG_HDCP_HDMI_CFG,
			 ADV7533_HDMI_CFG_HDCP_ENABLE |
				 ADV7533_HDMI_CFG_FRAME_ENCRYPTION,
			 0);
	hdmi_write(ADV7533_REG_INT(0), ADV7533_INT0_HDCP_AUTHENTICATED);
	hdmi_write(ADV7533_REG_INT(1),
		   ADV7533_INT1_BKSV | ADV7533_INT1_HDCP_ERROR);

	/* Mute the TV while the link is not encrypted yet */
	hdmi_update_bits(ADV7533_REG_GC(0), ADV7533_GC_AVMUTE_MASK,
			 ADV7533_GC_AVMUTE_SET);

	/* Authenticate first, the frames get encrypted once that passed */
	hdmi_update_bits(ADV7533_REG_HDCP_HDMI_CFG,
			 ADV7533_HDMI_CFG_HDCP_ENABLE |
				 ADV7533_HDMI_CFG_FRAME_ENCRYPTION,
			 ADV7533_HDMI_CFG_HDCP_ENABLE);

	connect->state = HDMI_CONNECT_BKSV;
	connect->start_us = timer_get_us();
}

static bool hdmi_connect_timed_out(const struct hdmi_connect *connect,
				   uint32_t timeout_us)
{
	return timer_get_us() - connect->start_us > timeout_us;
}

/* HDMI_CONNECT_BUSY while the handshake runs, then 0 or -1 */
static int hdmi_hdcp_poll(struct hdmi_connect *connect)
{
	switch (connect->state) {
	case HDMI_CONNECT_BKSV:
		/* A TV in standby never sends the BKSV */
		if (!(hdmi_read(ADV7533_REG_INT(1)) &
		      (ADV7533_INT1_BKSV | ADV7533_INT1_HDCP_ERROR))) {
			return hdmi_connect_timed_out(connect,
						      HDMI_BKSV_TIMEOUT_US)
				       ? -1
				       : HDMI_CONNECT_BUSY;
		}
		if (hdmi_hdcp_failed())
			return -1;

		/* Acknowledge it, the interrupt flags are write 1 to clear */
		hdmi_write(ADV7533_REG_INT(1), ADV7533_INT1_BKSV);
		connect->state = HDMI_CONNECT_AUTH;
		connect->start_us = timer_get_us();
		return HDMI_CONNECT_BUSY;
	case HDMI_CONNECT_AUTH:
		if (!(hdmi_read(ADV7533_REG_INT(0)) &
		      ADV7533_INT0_HDCP_AUTHENTICATED) &&
		    !hdmi_hdcp_failed()) {
			return hdmi_connect_timed_out(connect,
						      HDMI_HDCP_AUTH_TIMEOUT_US)
				       ? -1
				       : HDMI_CONNECT_BUSY;
		}
		if (hdmi_hdcp_failed())
			return -1;

		hdmi_write(ADV7533_REG_INT(0), ADV7533_INT0_HDCP_AUTHENTICATED);

		hdmi_update_bits(ADV7533_REG_GC(0), ADV7533_GC_AVMUTE_MASK,
				 ADV7533_GC_AVMUTE_CLEAR);
		hdmi_set_bit(ADV7533_REG_HDCP_HDMI_CFG,
			     ADV7533_HDMI_CFG_FRAME_ENCRYPTION);
		return 0;
	default:
		return -1;
	}
}

/* Authenticate the TV, then encrypt the frames */
int hdmi_hdcp_start(void)
{
	struct hdmi_connect connect;
	int ret;

	hdmi_hdcp_begin(&connect);
	while ((ret = hdmi_hdcp_poll(&connect)) == HDMI_CONNECT_BUSY)
		;

	return ret;
}

/* A 12 bit timing, the high 8 bits first and the low 4 in the top of the next */
static void hdmi_cec_write_timing(uint8_t reg, uint32_t val)
{
	hdmi_cec_write(reg, val >> 4);
	hdmi_cec_write(reg + 1, (val << 4) & 0xFF);
}

void hdmi_set_timing_generator(const struct dsi_timing *timing)
{
	if (!timing) {
		hdmi_cec_write(ADV7533_REG_CEC_DSI_INTERNAL_TIMING,
			       ADV7533_CEC_DSI_INTERNAL_TIMING_DISABLE);
		return;
	}

	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_HTOTAL, timing->htotal);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_HSYNC, timing->hsw);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_HFP, timing->hfp);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_HBP, timing->hbp);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_VTOTAL, timing->vtotal);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_VSYNC, timing->vsw);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_VFP, timing->vfp);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_VBP, timing->vbp);

	/* Restart it with the new timing, as the Linux adv7533 driver does */
	hdmi_cec_write(ADV7533_REG_CEC_DSI_INTERNAL_TIMING,
		       ADV7533_CEC_DSI_INTERNAL_TIMING_ENABLE);
	hdmi_cec_write(ADV7533_REG_CEC_DSI_INTERNAL_TIMING,
		       ADV7533_CEC_DSI_INTERNAL_TIMING_RESET);
	hdmi_cec_write(ADV7533_REG_CEC_DSI_INTERNAL_TIMING,
		       ADV7533_CEC_DSI_INTERNAL_TIMING_ENABLE);
}

void hdmi_set_interlaced_input(bool interlaced)
{
	hdmi_cec_update_bits(ADV7533_REG_CEC_DSI_VIDEO,
			     ADV7533_CEC_DSI_VIDEO_INTERLACED,
			     interlaced ? ADV7533_CEC_DSI_VIDEO_INTERLACED : 0);
}

void hdmi_set_refresh_rate(uint32_t hz)
{
	uint8_t rate;

	if (hz == 0)
		rate = ADV7533_LOW_REFRESH_RATE_NONE;
	else if (hz <= 24)
		rate = ADV7533_LOW_REFRESH_RATE_24HZ;
	else if (hz <= 25)
		rate = ADV7533_LOW_REFRESH_RATE_25HZ;
	else if (hz <= 30)
		rate = ADV7533_LOW_REFRESH_RATE_30HZ;
	else
		rate = ADV7533_LOW_REFRESH_RATE_NONE;

	hdmi_update_bits(ADV7533_REG_INFOFRAME_UPDATE,
			 ADV7533_LOW_REFRESH_RATE_MASK,
			 rate << ADV7533_LOW_REFRESH_RATE_SHIFT);
}

/* Frames, or fields of an interlaced mode, per second, rounded */
static uint32_t hdmi_refresh_rate(uint32_t vic, const struct dsi_timing *timing)
{
	const uint32_t frame = timing->htotal * timing->vtotal;
	uint32_t clock;

	if (dsi_get_vic_pixel_clock(vic, 24, &clock) != 0)
		return 0;

	/* The DSI clock in 100 Hz units, 4 clocks a pixel at 24 bpp on 3 lanes */
	clock *= 100 / 4;
	if (timing->interlaced)
		clock *= 2;

	return (clock + frame / 2) / frame;
}

/*
 * Take 48 kHz stereo from the S/PDIF input. The chip counts the pixel clocks itself, so
 * N is the same for all modes. Without a signal it sends no samples.
 */
static void hdmi_setup_audio(void)
{
	for (int i = 0; i < 3; i++) {
		hdmi_write(ADV7533_REG_AUDIO_N(i),
			   HDMI_AUDIO_N_48000 >> (8 * (2 - i)) & 0xFF);
	}
	hdmi_update_bits(ADV7533_REG_AUDIO_SOURCE, ADV7533_AUDIO_SOURCE_MASK,
			 FIELD_PREP(ADV7533_AUDIO_SOURCE_MASK,
				    ADV7533_AUDIO_SOURCE_SPDIF));
	hdmi_set_bit(ADV7533_REG_AUDIO_CONFIG,
		     ADV7533_AUDIO_CONFIG_SPDIF_ENABLE);
	hdmi_set_bit(ADV7533_REG_PACKET_ENABLE1,
		     ADV7533_PACKET_ENABLE1_N_CTS |
			     ADV7533_PACKET_ENABLE1_AUDIO_SAMPLE |
			     ADV7533_PACKET_ENABLE1_AUDIO_INFOFRAME);
}

void hdmi_connect_start(struct hdmi_connect *connect, uint32_t vic)
{
	constexpr uint32_t lanes = 3;

	struct dsi_timing timing;
	uint32_t width, height;
	bool known;
	int i;

	hdmi_update_bits(ADV7533_REG_POWER, ADV7533_POWER_POWER_DOWN, 0);

	hdmi_update_bits(ADV7533_REG_POWER2, ADV7533_REG_POWER2_HPD_SRC_MASK,
			 ADV7533_REG_POWER2_HPD_SRC_HPD);

	for (i = 0; i < ARRAY_SIZE(adv7533_fixed_registers); i++) {
		hdmi_write(adv7533_fixed_registers[i].reg,
			   adv7533_fixed_registers[i].val);
	}

	for (i = 0; i < ARRAY_SIZE(adv7533_cec_fixed_registers); i++) {
		hdmi_cec_write(adv7533_cec_fixed_registers[i].reg,
			       adv7533_cec_fixed_registers[i].val);
	}

	/* Set number of dsi lanes */
	hdmi_cec_write(ADV7533_REG_CEC_DSI_LANES,
		       lanes << ADV7533_CEC_DSI_LANES_SHIFT);

	/* Set pixel clock divider mode */
	hdmi_cec_write(ADV7533_REG_CEC_DSI_CLOCK_DIV,
		       adv7533_clock_div_by_lanes[lanes - 2]
			       << ADV7533_CEC_DSI_CLOCK_DIV_SHIFT);

	known = dsi_get_vic_timing(vic, &timing) == 0;

	hdmi_set_interlaced_input(known && timing.interlaced);

	/*
	 * Regenerate the sync from the timing of the mode, the default of the
	 * Linux adv7533 driver. Interlaced modes keep the sync of the stream.
	 */
	if (known && !timing.interlaced)
		hdmi_set_timing_generator(&timing);
	else
		hdmi_set_timing_generator(nullptr);

	hdmi_set_refresh_rate(known ? hdmi_refresh_rate(vic, &timing) : 0);

	/* GC Packet Enable */
	hdmi_write(ADV7533_REG_PACKET_ENABLE0, ADV7533_PACKET_ENABLE_GC);

	/* Down Dither Output Colour Depth - 8 Bit (default) */
	hdmi_write(ADV7533_REG_DOWN_DITHER, ADV7533_DOWN_DITHER_8BIT);

	/*
	 * HDMI Output Settings
	 */
	/* Set HDMI/DVI Mode Select = HDMI Mode Enabled */
	hdmi_set_bit(ADV7533_REG_HDCP_HDMI_CFG, ADV7533_HDMI_CFG_MODE_HDMI);

	/*
	 * Leave the color depth unindicated. HDMI 1.4 allows a depth in the
	 * GC packet only for sinks that declare Deep Color.
	 */
	hdmi_clr_bit(ADV7533_REG_GC(1), ADV7533_GC_COLOR_DEPTH_MASK);

	/* The SD modes are 4:3, as the Linux adv7511 driver sends them */
	if (dsi_get_vic_resolution(vic, &width, &height) == 0 && width < 1280)
		hdmi_set_aspect_ratio(HDMI_ASPECT_RATIO_4_3);
	else
		hdmi_set_aspect_ratio(HDMI_ASPECT_RATIO_16_9);

	/*
	 * The IFTU sends limited range RGB, the default of the CE formats.
	 * CEA-861 allows another range only for sinks whose EDID can select it.
	 */
	hdmi_set_rgb_quantization_range(HDMI_QUANTIZATION_RANGE_DEFAULT);

	/* Name the source, TVs show the product and use the game picture mode */
	hdmi_set_spd(HDMI_SPD_DEFAULT_VENDOR, HDMI_SPD_DEFAULT_PRODUCT,
		     HDMI_SPD_SOURCE_GAME);

	hdmi_setup_audio();

	/* Set V1P2 Enable = +1.2V */
	hdmi_set_bit(ADV7533_REG_V1P2, ADV7533_V1P2_ENABLE);

	/* Send the video, the black image may be left on from before */
	hdmi_clr_bit(ADV7533_REG_BLACK_IMAGE, ADV7533_BLACK_IMAGE_ENABLE);

	/* Disable test mode */
	hdmi_cec_clr_bit(ADV7533_REG_CEC_TEST_MODE,
			 ADV7533_CEC_TEST_MODE_ENABLE);

	/* Enable hdmi */
	hdmi_cec_write(ADV7533_REG_CEC_HDMI_ENABLE, ADV7533_CEC_HDMI_ENABLE);

	/* Let the TV lock onto the link before the HDCP handshake */
	connect->state = HDMI_CONNECT_RX_SENSE;
	connect->start_us = timer_get_us();
}

static int hdmi_connect_done(struct hdmi_connect *connect, int ret)
{
	connect->state = HDMI_CONNECT_DONE;
	connect->ret = ret;
	return ret;
}

int hdmi_connect_poll(struct hdmi_connect *connect)
{
	int ret;

	switch (connect->state) {
	case HDMI_CONNECT_RX_SENSE:
		if (!(hdmi_read(ADV7533_REG_STATUS) &
		      ADV7533_STATUS_RX_SENSE)) {
			return hdmi_connect_timed_out(connect,
						      HDMI_LINK_TIMEOUT_US)
				       ? hdmi_connect_done(connect, -1)
				       : HDMI_CONNECT_BUSY;
		}
		connect->state = HDMI_CONNECT_PLL;
		connect->start_us = timer_get_us();
		return HDMI_CONNECT_BUSY;
	case HDMI_CONNECT_PLL:
		if (!(hdmi_read(ADV7533_REG_PLL_STATUS) &
		      ADV7533_PLL_STATUS_LOCKED)) {
			return hdmi_connect_timed_out(connect,
						      HDMI_LINK_TIMEOUT_US)
				       ? hdmi_connect_done(connect, -1)
				       : HDMI_CONNECT_BUSY;
		}
		connect->state = HDMI_CONNECT_SETTLE;
		connect->start_us = timer_get_us();
		return HDMI_CONNECT_BUSY;
	case HDMI_CONNECT_SETTLE:
		if (timer_get_us() - connect->start_us <
		    HDMI_LINK_SETTLE_MS * 1000) {
			return HDMI_CONNECT_BUSY;
		}
		connect->attempts = 0;
		hdmi_hdcp_begin(connect);
		return HDMI_CONNECT_BUSY;
	case HDMI_CONNECT_BKSV:
	case HDMI_CONNECT_AUTH:
		ret = hdmi_hdcp_poll(connect);
		if (ret != -1)
			return ret == 0 ? hdmi_connect_done(connect, 0) : ret;

		/*
		 * The ADV7533 of retail units has a bit set in its one-time
		 * programmable memory that keeps HDCP from being disabled: the
		 * TV only gets a black image unless the frames are encrypted,
		 * the test pattern of the chip included. So try the handshake
		 * again before giving up on it.
		 */
		if (++connect->attempts < HDMI_HDCP_ATTEMPTS) {
			hdmi_hdcp_begin(connect);
			return HDMI_CONNECT_BUSY;
		}

		/* Plain frames, for a part without that bit */
		hdmi_hdcp_stop();
		return hdmi_connect_done(connect, -1);
	case HDMI_CONNECT_IDLE:
		return -1;
	case HDMI_CONNECT_DONE:
		break;
	}

	return connect->ret;
}

int hdmi_connect(uint32_t vic)
{
	struct hdmi_connect connect;
	int ret;

	hdmi_connect_start(&connect, vic);
	while ((ret = hdmi_connect_poll(&connect)) == HDMI_CONNECT_BUSY)
		;

	return ret;
}

void hdmi_set_spd(const char *vendor, const char *product,
		  enum hdmi_spd_source source)
{
	uint8_t frame[HDMI_INFOFRAME_HEADER + HDMI_SPD_LENGTH] = {
		HDMI_INFOFRAME_TYPE_SPD,
		HDMI_SPD_VERSION,
		HDMI_SPD_LENGTH,
	};
	uint8_t sum = 0;
	uint32_t i;

	for (i = 0; i < HDMI_SPD_VENDOR_SIZE && vendor[i]; i++)
		frame[HDMI_SPD_VENDOR + i] = vendor[i];
	for (i = 0; i < HDMI_SPD_PRODUCT_SIZE && product[i]; i++)
		frame[HDMI_SPD_PRODUCT + i] = product[i];
	frame[HDMI_SPD_SOURCE] = source;

	/* All the bytes of an infoframe add up to 0 */
	for (i = 0; i < sizeof(frame); i++)
		sum += frame[i];
	frame[HDMI_INFOFRAME_CHECKSUM] = -sum;

	/* Like the Linux adv7511 driver, hold the packet while it changes */
	hdmi_clr_bit(ADV7533_REG_PACKET_ENABLE0, ADV7533_PACKET_ENABLE_SPD);
	for (i = 0; i < sizeof(frame); i++)
		hdmi_packet_write(ADV7533_PACKET_SPD(i), frame[i]);
	hdmi_set_bit(ADV7533_REG_PACKET_ENABLE0, ADV7533_PACKET_ENABLE_SPD);
}

void hdmi_clear_spd(void)
{
	hdmi_clr_bit(ADV7533_REG_PACKET_ENABLE0, ADV7533_PACKET_ENABLE_SPD);
}

void hdmi_set_aspect_ratio(enum hdmi_aspect_ratio aspect)
{
	hdmi_update_bits(ADV7533_REG_VIDEO_CFG, ADV7533_VIDEO_CFG_ASPECT_16_9,
			 aspect == HDMI_ASPECT_RATIO_16_9
				 ? ADV7533_VIDEO_CFG_ASPECT_16_9
				 : 0);

	/* The active format fills the picture */
	hdmi_update_bits(ADV7533_REG_AVI_INFOFRAME(1),
			 ADV7533_AVI_INFOFRAME1_PICTURE_ASPECT_MASK |
				 ADV7533_AVI_INFOFRAME1_ACTIVE_ASPECT_MASK,
			 aspect << ADV7533_AVI_INFOFRAME1_PICTURE_ASPECT_SHIFT |
				 ADV7533_AVI_INFOFRAME1_ACTIVE_ASPECT_PICTURE);
}

void hdmi_set_rgb_quantization_range(enum hdmi_quantization_range range)
{
	hdmi_update_bits(ADV7533_REG_AVI_INFOFRAME(2),
			 ADV7533_AVI_INFOFRAME2_Q_MASK,
			 range << ADV7533_AVI_INFOFRAME2_Q_SHIFT);
}

void hdmi_cec_enable(void)
{
	hdmi_clr_bit(ADV7533_REG_CEC_CTRL, ADV7533_CEC_CTRL_POWER_DOWN);

	hdmi_cec_write(ADV7533_REG_CEC_SOFT_RESET, ADV7533_CEC_SOFT_RESET);
	hdmi_cec_write(ADV7533_REG_CEC_SOFT_RESET, 0);

	hdmi_cec_write(ADV7533_REG_CEC_RX_BUFFERS, ADV7533_CEC_RX_BUFFERS_ALL);
	hdmi_cec_write(ADV7533_REG_CEC_CLK_DIV,
		       HDMI_CEC_CLOCK_DIV << ADV7533_CEC_CLK_DIV_SHIFT |
			       ADV7533_CEC_POWER_ON);

	/* Drop the frames received before */
	hdmi_cec_write(ADV7533_REG_CEC_RX_BUFFERS,
		       ADV7533_CEC_RX_BUFFERS_ALL |
			       ADV7533_CEC_RX_BUFFERS_CLEAR(0) |
			       ADV7533_CEC_RX_BUFFERS_CLEAR(1) |
			       ADV7533_CEC_RX_BUFFERS_CLEAR(2));
	hdmi_cec_write(ADV7533_REG_CEC_RX_BUFFERS, ADV7533_CEC_RX_BUFFERS_ALL);

	hdmi_cec_clr_bit(ADV7533_REG_CEC_TX_ENABLE, ADV7533_CEC_TX_ENABLE);
	hdmi_cec_update_bits(ADV7533_REG_CEC_TX_RETRY,
			     ADV7533_CEC_TX_RETRY_MASK,
			     HDMI_CEC_TX_RETRIES << ADV7533_CEC_TX_RETRY_SHIFT);

	hdmi_cec_set_logical_address(CEC_LOG_ADDR_UNREGISTERED);
}

void hdmi_cec_disable(void)
{
	hdmi_cec_set_logical_address(CEC_LOG_ADDR_UNREGISTERED);
	hdmi_cec_update_bits(ADV7533_REG_CEC_CLK_DIV, ADV7533_CEC_POWER_MASK,
			     0);
}

void hdmi_cec_set_logical_address(uint8_t addr)
{
	if (addr >= CEC_LOG_ADDR_UNREGISTERED) {
		hdmi_cec_update_bits(ADV7533_REG_CEC_LOG_ADDR_MASK,
				     ADV7533_CEC_LOG_ADDR_MASK_ALL, 0);
		return;
	}

	hdmi_cec_update_bits(ADV7533_REG_CEC_LOG_ADDR_0_1,
			     ADV7533_CEC_LOG_ADDR_0_MASK, addr);
	hdmi_cec_update_bits(ADV7533_REG_CEC_LOG_ADDR_MASK,
			     ADV7533_CEC_LOG_ADDR_MASK_ALL,
			     ADV7533_CEC_LOG_ADDR_MASK_0);
}

int hdmi_cec_transmit_start(struct hdmi_cec_tx *tx, const uint8_t *frame,
			    uint32_t len)
{
	uint32_t i;

	if (len == 0 || len > HDMI_CEC_FRAME_SIZE)
		return -1;

	hdmi_write(ADV7533_REG_INT(1), HDMI_CEC_TX_DONE);
	for (i = 0; i < len; i++)
		hdmi_cec_write(ADV7533_REG_CEC_TX_FRAME(i), frame[i]);
	hdmi_cec_write(ADV7533_REG_CEC_TX_FRAME_LEN, len);
	hdmi_cec_write(ADV7533_REG_CEC_TX_ENABLE, ADV7533_CEC_TX_ENABLE);

	tx->start_us = timer_get_us();
	return 0;
}

int hdmi_cec_transmit_poll(const struct hdmi_cec_tx *tx)
{
	const uint8_t status = hdmi_read(ADV7533_REG_INT(1)) & HDMI_CEC_TX_DONE;

	if (!status && timer_get_us() - tx->start_us <= HDMI_CEC_TX_TIMEOUT_US)
		return HDMI_CEC_TX_BUSY;

	hdmi_write(ADV7533_REG_INT(1), status);

	if (status & ADV7533_INT1_CEC_TX_READY)
		return 0;
	if (status & ADV7533_INT1_CEC_TX_ARBIT_LOST)
		return -2;
	return -1;
}

int hdmi_cec_transmit(const uint8_t *frame, uint32_t len)
{
	struct hdmi_cec_tx tx;
	int ret;

	if (hdmi_cec_transmit_start(&tx, frame, len) < 0)
		return -1;
	while ((ret = hdmi_cec_transmit_poll(&tx)) == HDMI_CEC_TX_BUSY)
		;

	return ret;
}

int hdmi_cec_receive(uint8_t *frame)
{
	const uint8_t status = hdmi_cec_read(ADV7533_REG_CEC_RX_STATUS);
	uint8_t order, oldest = 0;
	int buf = -1;
	uint32_t len, i;

	for (i = 0; i < ADV7533_CEC_RX_BUFFER_COUNT; i++) {
		order = ADV7533_CEC_RX_STATUS_ORDER(status, i);
		if (order != 0 && (buf < 0 || order < oldest)) {
			buf = i;
			oldest = order;
		}
	}
	if (buf < 0)
		return 0;

	len = hdmi_cec_read(adv7533_cec_rx_frame_len[buf]) &
	      ADV7533_CEC_RX_FRAME_LEN_MASK;
	len = min(len, HDMI_CEC_FRAME_SIZE);
	for (i = 0; i < len; i++)
		frame[i] = hdmi_cec_read(adv7533_cec_rx_frame[buf] + i);

	/* Hand the buffer back to the engine */
	hdmi_cec_write(ADV7533_REG_CEC_RX_BUFFERS,
		       ADV7533_CEC_RX_BUFFERS_ALL |
			       ADV7533_CEC_RX_BUFFERS_CLEAR(buf));
	hdmi_cec_write(ADV7533_REG_CEC_RX_BUFFERS, ADV7533_CEC_RX_BUFFERS_ALL);
	hdmi_write(ADV7533_REG_INT(1), ADV7533_INT1_CEC_RX_READY(buf));

	return len;
}

void hdmi_hotplug_init(struct hdmi_hotplug *hotplug, uint32_t vic)
{
	*hotplug = (struct hdmi_hotplug){
		.vic = vic,
		.connected = hdmi_get_hpd_state(),
		.check_us = timer_get_us(),
	};
}

static void hdmi_hotplug_connect(struct hdmi_hotplug *hotplug)
{
	hdmi_connect_start(&hotplug->connect, hotplug->vic);
}

/* A connect was started and is not done yet */
static bool hdmi_hotplug_connecting(const struct hdmi_hotplug *hotplug)
{
	const enum hdmi_connect_state state = hotplug->connect.state;

	return state != HDMI_CONNECT_IDLE && state != HDMI_CONNECT_DONE;
}

/* Step the connect, the event once it is done */
static enum hdmi_hotplug_event hdmi_hotplug_step(struct hdmi_hotplug *hotplug)
{
	const int ret = hdmi_connect_poll(&hotplug->connect);

	if (ret == HDMI_CONNECT_BUSY)
		return HDMI_HOTPLUG_NONE;

	hotplug->check_us = timer_get_us();
	return ret == 0 ? HDMI_HOTPLUG_CONNECTED : HDMI_HOTPLUG_CONNECT_FAILED;
}

enum hdmi_hotplug_event hdmi_hotplug_poll(struct hdmi_hotplug *hotplug)
{
	if (!hdmi_get_hpd_state()) {
		if (!hotplug->connected)
			return HDMI_HOTPLUG_NONE;
		if (!hotplug->low) {
			hotplug->low = true;
			hotplug->low_us = timer_get_us();
			return HDMI_HOTPLUG_NONE;
		}
		if (timer_get_us() - hotplug->low_us < HDMI_HPD_LOW_US)
			return HDMI_HOTPLUG_NONE;

		hotplug->connected = false;
		hotplug->low = false;
		hotplug->connect.state = HDMI_CONNECT_IDLE;
		return HDMI_HOTPLUG_UNPLUGGED;
	}

	hotplug->low = false;
	if (hdmi_hotplug_connecting(hotplug))
		return hdmi_hotplug_step(hotplug);

	if (!hotplug->connected) {
		hotplug->connected = true;
		hotplug->retries = 0;
		hdmi_hotplug_connect(hotplug);
		return HDMI_HOTPLUG_NONE;
	}

	/*
	 * A failed handshake, or a link check the TV failed later, leaves the
	 * retail ADV7533 sending black, so connect again a few times
	 */
	if (timer_get_us() - hotplug->check_us < HDMI_HDCP_CHECK_US)
		return HDMI_HOTPLUG_NONE;
	hotplug->check_us = timer_get_us();

	if (hdmi_hdcp_running()) {
		hotplug->retries = 0;
		return HDMI_HOTPLUG_NONE;
	}
	if (hotplug->retries >= HDMI_HDCP_RETRIES)
		return HDMI_HOTPLUG_NONE;

	hotplug->retries++;
	hdmi_hotplug_connect(hotplug);
	return HDMI_HOTPLUG_NONE;
}
