/* SPDX-License-Identifier: MIT */
#ifndef HDMI_H
#define HDMI_H

#include <stdint.h>
#include "dsi.h"

/* Source device types of the SPD infoframe, as in CEA-861 */
enum hdmi_spd_source {
	HDMI_SPD_SOURCE_UNKNOWN = 0x00,
	HDMI_SPD_SOURCE_DIGITAL_STB = 0x01,
	HDMI_SPD_SOURCE_DVD = 0x02,
	HDMI_SPD_SOURCE_D_VHS = 0x03,
	HDMI_SPD_SOURCE_HDD_VIDEO = 0x04,
	HDMI_SPD_SOURCE_DVC = 0x05,
	HDMI_SPD_SOURCE_DSC = 0x06,
	HDMI_SPD_SOURCE_VIDEO_CD = 0x07,
	HDMI_SPD_SOURCE_GAME = 0x08,
	HDMI_SPD_SOURCE_PC = 0x09,
	HDMI_SPD_SOURCE_BLU_RAY = 0x0A,
	HDMI_SPD_SOURCE_SUPER_AUDIO_CD = 0x0B,
	HDMI_SPD_SOURCE_HD_DVD = 0x0C,
	HDMI_SPD_SOURCE_PMP = 0x0D,
};

/* RGB quantization range of the AVI infoframe, as in CEA-861 */
enum hdmi_quantization_range {
	/* Limited for the CE video formats, full for the IT ones */
	HDMI_QUANTIZATION_RANGE_DEFAULT = 0,
	HDMI_QUANTIZATION_RANGE_LIMITED = 1,
	HDMI_QUANTIZATION_RANGE_FULL = 2,
};

/* Picture aspect ratio of the AVI infoframe, as in CEA-861 */
enum hdmi_aspect_ratio {
	HDMI_ASPECT_RATIO_4_3 = 1,
	HDMI_ASPECT_RATIO_16_9 = 2,
};

/*
 * hdmi_connect() in steps, for a caller that cannot wait seconds:
 * hdmi_connect_start() sets the link up and hdmi_connect_poll() moves on
 * without waiting, until the link and HDCP are up or it gave up
 */
enum hdmi_connect_state {
	HDMI_CONNECT_IDLE,     /* Not started, or dropped on an unplug */
	HDMI_CONNECT_RX_SENSE, /* The TV loading the TMDS lines */
	HDMI_CONNECT_PLL,      /* The PLL locking */
	HDMI_CONNECT_SETTLE,   /* The TV locking onto the link */
	HDMI_CONNECT_BKSV,     /* The TV answering the HDCP handshake */
	HDMI_CONNECT_AUTH,     /* The HDCP authentication */
	HDMI_CONNECT_DONE,
};

struct hdmi_connect {
	enum hdmi_connect_state state;
	uint32_t start_us; /* When the state began */
	int attempts;	   /* HDCP handshakes that failed */
	int ret;	   /* What hdmi_connect() returns, once done */
};

/* hdmi_connect_poll() until the connect is done */
#define HDMI_CONNECT_BUSY 1

/* A CEC frame on its way out, see hdmi_cec_transmit_start() */
struct hdmi_cec_tx {
	uint32_t start_us;
};

/* hdmi_cec_transmit_poll() until the frame is out */
#define HDMI_CEC_TX_BUSY 1

/* The size of an EDID block, see hdmi_read_edid_block() */
#define HDMI_EDID_BLOCK_SIZE 128

/*
 * Follows the hot plug line, for a TV that is plugged in later, replugged or
 * switched off and on. The ADV7533 resets most of its registers while the
 * line is low, as the Linux adv7511 driver notes, so the link and HDCP have
 * to be started again once it is back. That also puts back the defaults of
 * hdmi_connect(), set again any infoframe setting changed after it.
 *
 * It also checks every second that the frames are still encrypted, and when
 * the handshake failed or the TV failed a link check later, connects again,
 * up to three times in a row until HDCP works again.
 *
 * A connect takes seconds, hdmi_hotplug_poll() steps it with
 * hdmi_connect_poll() and reports it once it is done.
 */
struct hdmi_hotplug {
	uint32_t vic;
	bool connected;
	bool low; /* The line has been low since low_us */
	uint32_t low_us;
	uint32_t check_us; /* When HDCP was last checked */
	int retries;	   /* Connects since HDCP last worked */
	struct hdmi_connect connect;
};

enum hdmi_hotplug_event {
	HDMI_HOTPLUG_NONE,
	HDMI_HOTPLUG_UNPLUGGED,
	/* Back, or connected again after HDCP failed, link and HDCP up */
	HDMI_HOTPLUG_CONNECTED,
	/* Back or connected again, but hdmi_connect() returned -1 */
	HDMI_HOTPLUG_CONNECT_FAILED,
};

/*
 * CEC, the bus the TV sends its remote keys on. A frame is a header byte,
 * initiator << 4 | destination, then an opcode and its operands, as in
 * HDMI CEC. See cec.h for the messages.
 */
#define HDMI_CEC_FRAME_SIZE 16

/* Returns -1 when syscon or the chip does not answer */
[[nodiscard]] int hdmi_init(void);
int hdmi_get_hpd_state(void);

/*
 * Read EDID block 0 to 255 of the TV into buf, HDMI_EDID_BLOCK_SIZE bytes,
 * from the TV itself and not from an earlier read. Needs the chip powered up
 * by hdmi_connect() and the TV plugged in. -1 when the TV did not answer.
 * Byte 126 of block 0 counts the blocks after it, read no further: a block
 * past them is not reported as an error.
 */
[[nodiscard]] int hdmi_read_edid_block(uint32_t block, uint8_t *buf);
/*
 * Start the link and HDCP for the DSI_VIC_* the head sends, -1 when the video
 * goes out without HDCP. Retail units only show encrypted frames, the TV then
 * gets a black image.
 */
[[nodiscard]] int hdmi_connect(uint32_t vic);
void hdmi_connect_start(struct hdmi_connect *connect, uint32_t vic);
/* HDMI_CONNECT_BUSY, then what hdmi_connect() returns */
[[nodiscard]] int hdmi_connect_poll(struct hdmi_connect *connect);
/*
 * Regenerate the sync in the ADV7533 from a timing that matches the one of
 * the DSI stream, or with nullptr take it from the stream.
 */
void hdmi_set_timing_generator(const struct dsi_timing *timing);
/*
 * Start following the line for the DSI_VIC_* the head sends, after the first
 * hdmi_connect() or instead of it when no TV was plugged in.
 */
void hdmi_hotplug_init(struct hdmi_hotplug *hotplug, uint32_t vic);
/* Call it often, it connects when a TV is back or HDCP failed, never waits */
enum hdmi_hotplug_event hdmi_hotplug_poll(struct hdmi_hotplug *hotplug);

/* Tell the ADV7533 whether the DSI stream is interlaced, hdmi_connect() does it */
void hdmi_set_interlaced_input(bool interlaced);
/*
 * Tell the ADV7533 the frames, or fields, per second of the stream, rates of
 * 30 Hz and less need it. hdmi_connect() does it, 0 means unknown.
 */
void hdmi_set_refresh_rate(uint32_t hz);
/*
 * Authenticate the TV and encrypt the frames, hdmi_connect() does it. -1 when
 * the TV did not answer or failed, the TV is then left muted.
 */
[[nodiscard]] int hdmi_hdcp_start(void);
/* Send plain frames and unmute the TV, a retail unit then shows black */
void hdmi_hdcp_stop(void);

/*
 * Send an SPD (source product description) infoframe. TVs show the product
 * name and can pick a picture mode from the source type. The vendor keeps
 * its first 8 characters and the product its first 16.
 */
void hdmi_set_spd(const char *vendor, const char *product,
		  enum hdmi_spd_source source);
/* Stop sending the SPD infoframe */
void hdmi_clear_spd(void);
/*
 * Tell the TV the aspect ratio of the picture. It also picks the VIC of the
 * 480p and 576p modes, 2 or 3 and 17 or 18. hdmi_connect() sends 4:3 for
 * them and 16:9 for the HD modes.
 */
void hdmi_set_aspect_ratio(enum hdmi_aspect_ratio aspect);
/* Tell the TV which range the RGB pixels use */
void hdmi_set_rgb_quantization_range(enum hdmi_quantization_range range);

/*
 * Power up and reset the CEC engine, with no logical address. Needs the chip
 * powered up by hdmi_connect().
 */
void hdmi_cec_enable(void);
void hdmi_cec_disable(void);
/*
 * Acknowledge and receive the frames sent to addr, besides the broadcast
 * ones. CEC_LOG_ADDR_UNREGISTERED only receives the broadcast frames.
 */
void hdmi_cec_set_logical_address(uint8_t addr);
/*
 * Send a frame of 1 to HDMI_CEC_FRAME_SIZE bytes and wait for it to go out.
 * 0 when it was acknowledged, -1 when it was not after the retransmissions,
 * -2 when another initiator won the bus.
 */
[[nodiscard]] int hdmi_cec_transmit(const uint8_t *frame, uint32_t len);
/*
 * The same in steps: start sending the frame, -1 for a bad length, then
 * poll until it is out. Only one frame goes out at a time.
 */
[[nodiscard]] int hdmi_cec_transmit_start(struct hdmi_cec_tx *tx,
					  const uint8_t *frame, uint32_t len);
/* HDMI_CEC_TX_BUSY, then what hdmi_cec_transmit() returns */
[[nodiscard]] int hdmi_cec_transmit_poll(const struct hdmi_cec_tx *tx);
/*
 * Take the oldest received frame, HDMI_CEC_FRAME_SIZE bytes at most, and
 * return its length. 0 when no frame came.
 */
[[nodiscard]] int hdmi_cec_receive(uint8_t *frame);

#endif
