/* SPDX-License-Identifier: MIT */
#ifndef CEC_H
#define CEC_H

#include <stdint.h>
#include "hdmi.h"

/*
 * HDMI CEC as a playback device: the TV forwards its remote keys to the
 * active source. Message and operand names follow the Linux CEC API.
 */

/* Logical addresses */
#define CEC_LOG_ADDR_TV		  0
#define CEC_LOG_ADDR_PLAYBACK_1	  4
#define CEC_LOG_ADDR_PLAYBACK_2	  8
#define CEC_LOG_ADDR_PLAYBACK_3	  11
#define CEC_LOG_ADDR_UNREGISTERED 15
#define CEC_LOG_ADDR_BROADCAST	  15

/* No physical address, the EDID did not give one */
#define CEC_PHYS_ADDR_INVALID 0xFFFF

/* Messages */
#define CEC_MSG_FEATURE_ABORT		 0x00
#define CEC_MSG_IMAGE_VIEW_ON		 0x04
#define CEC_MSG_STANDBY			 0x36
#define CEC_MSG_USER_CONTROL_PRESSED	 0x44
#define CEC_MSG_USER_CONTROL_RELEASED	 0x45
#define CEC_MSG_GIVE_OSD_NAME		 0x46
#define CEC_MSG_SET_OSD_NAME		 0x47
#define CEC_MSG_ROUTING_CHANGE		 0x80
#define CEC_MSG_ROUTING_INFORMATION	 0x81
#define CEC_MSG_ACTIVE_SOURCE		 0x82
#define CEC_MSG_GIVE_PHYSICAL_ADDR	 0x83
#define CEC_MSG_REPORT_PHYSICAL_ADDR	 0x84
#define CEC_MSG_REQUEST_ACTIVE_SOURCE	 0x85
#define CEC_MSG_SET_STREAM_PATH		 0x86
#define CEC_MSG_DEVICE_VENDOR_ID	 0x87
#define CEC_MSG_GIVE_DEVICE_VENDOR_ID	 0x8C
#define CEC_MSG_MENU_REQUEST		 0x8D
#define CEC_MSG_MENU_STATUS		 0x8E
#define CEC_MSG_GIVE_DEVICE_POWER_STATUS 0x8F
#define CEC_MSG_REPORT_POWER_STATUS	 0x90
#define CEC_MSG_INACTIVE_SOURCE		 0x9D
#define CEC_MSG_CEC_VERSION		 0x9E
#define CEC_MSG_GET_CEC_VERSION		 0x9F
#define CEC_MSG_ABORT			 0xFF

/* Operands */
#define CEC_OP_ABORT_UNRECOGNIZED_OP 0
#define CEC_OP_ABORT_REFUSED	     4
#define CEC_OP_PRIM_DEVTYPE_PLAYBACK 4
#define CEC_OP_CEC_VERSION_1_4	     5
#define CEC_OP_MENU_STATE_ACTIVATED  0
#define CEC_OP_POWER_STATUS_ON	     0

/* UI commands, the keys of User Control Pressed */
#define CEC_OP_UI_CMD_SELECT			   0x00
#define CEC_OP_UI_CMD_UP			   0x01
#define CEC_OP_UI_CMD_DOWN			   0x02
#define CEC_OP_UI_CMD_LEFT			   0x03
#define CEC_OP_UI_CMD_RIGHT			   0x04
#define CEC_OP_UI_CMD_RIGHT_UP			   0x05
#define CEC_OP_UI_CMD_RIGHT_DOWN		   0x06
#define CEC_OP_UI_CMD_LEFT_UP			   0x07
#define CEC_OP_UI_CMD_LEFT_DOWN			   0x08
#define CEC_OP_UI_CMD_DEVICE_ROOT_MENU		   0x09
#define CEC_OP_UI_CMD_DEVICE_SETUP_MENU		   0x0A
#define CEC_OP_UI_CMD_CONTENTS_MENU		   0x0B
#define CEC_OP_UI_CMD_FAVORITE_MENU		   0x0C
#define CEC_OP_UI_CMD_BACK			   0x0D
#define CEC_OP_UI_CMD_MEDIA_TOP_MENU		   0x10
#define CEC_OP_UI_CMD_MEDIA_CONTEXT_SENSITIVE_MENU 0x11
#define CEC_OP_UI_CMD_NUMBER_ENTRY_MODE		   0x1D
#define CEC_OP_UI_CMD_NUMBER_11			   0x1E
#define CEC_OP_UI_CMD_NUMBER_12			   0x1F
#define CEC_OP_UI_CMD_NUMBER_0_OR_NUMBER_10	   0x20
#define CEC_OP_UI_CMD_NUMBER_1			   0x21
#define CEC_OP_UI_CMD_NUMBER_2			   0x22
#define CEC_OP_UI_CMD_NUMBER_3			   0x23
#define CEC_OP_UI_CMD_NUMBER_4			   0x24
#define CEC_OP_UI_CMD_NUMBER_5			   0x25
#define CEC_OP_UI_CMD_NUMBER_6			   0x26
#define CEC_OP_UI_CMD_NUMBER_7			   0x27
#define CEC_OP_UI_CMD_NUMBER_8			   0x28
#define CEC_OP_UI_CMD_NUMBER_9			   0x29
#define CEC_OP_UI_CMD_DOT			   0x2A
#define CEC_OP_UI_CMD_ENTER			   0x2B
#define CEC_OP_UI_CMD_CLEAR			   0x2C
#define CEC_OP_UI_CMD_NEXT_FAVORITE		   0x2F
#define CEC_OP_UI_CMD_CHANNEL_UP		   0x30
#define CEC_OP_UI_CMD_CHANNEL_DOWN		   0x31
#define CEC_OP_UI_CMD_PREVIOUS_CHANNEL		   0x32
#define CEC_OP_UI_CMD_SOUND_SELECT		   0x33
#define CEC_OP_UI_CMD_INPUT_SELECT		   0x34
#define CEC_OP_UI_CMD_DISPLAY_INFORMATION	   0x35
#define CEC_OP_UI_CMD_HELP			   0x36
#define CEC_OP_UI_CMD_PAGE_UP			   0x37
#define CEC_OP_UI_CMD_PAGE_DOWN			   0x38
#define CEC_OP_UI_CMD_POWER			   0x40
#define CEC_OP_UI_CMD_VOLUME_UP			   0x41
#define CEC_OP_UI_CMD_VOLUME_DOWN		   0x42
#define CEC_OP_UI_CMD_MUTE			   0x43
#define CEC_OP_UI_CMD_PLAY			   0x44
#define CEC_OP_UI_CMD_STOP			   0x45
#define CEC_OP_UI_CMD_PAUSE			   0x46
#define CEC_OP_UI_CMD_RECORD			   0x47
#define CEC_OP_UI_CMD_REWIND			   0x48
#define CEC_OP_UI_CMD_FAST_FORWARD		   0x49
#define CEC_OP_UI_CMD_EJECT			   0x4A
#define CEC_OP_UI_CMD_SKIP_FORWARD		   0x4B
#define CEC_OP_UI_CMD_SKIP_BACKWARD		   0x4C
#define CEC_OP_UI_CMD_STOP_RECORD		   0x4D
#define CEC_OP_UI_CMD_PAUSE_RECORD		   0x4E
#define CEC_OP_UI_CMD_ANGLE			   0x50
#define CEC_OP_UI_CMD_SUB_PICTURE		   0x51
#define CEC_OP_UI_CMD_VIDEO_ON_DEMAND		   0x52
#define CEC_OP_UI_CMD_ELECTRONIC_PROGRAM_GUIDE	   0x53
#define CEC_OP_UI_CMD_TIMER_PROGRAMMING		   0x54
#define CEC_OP_UI_CMD_INITIAL_CONFIGURATION	   0x55
#define CEC_OP_UI_CMD_SELECT_BROADCAST_TYPE	   0x56
#define CEC_OP_UI_CMD_SELECT_SOUND_PRESENTATION	   0x57
#define CEC_OP_UI_CMD_AUDIO_DESCRIPTION		   0x58
#define CEC_OP_UI_CMD_INTERNET			   0x59
#define CEC_OP_UI_CMD_3D_MODE			   0x5A
#define CEC_OP_UI_CMD_PLAY_FUNCTION		   0x60
#define CEC_OP_UI_CMD_PAUSE_PLAY_FUNCTION	   0x61
#define CEC_OP_UI_CMD_RECORD_FUNCTION		   0x62
#define CEC_OP_UI_CMD_PAUSE_RECORD_FUNCTION	   0x63
#define CEC_OP_UI_CMD_STOP_FUNCTION		   0x64
#define CEC_OP_UI_CMD_MUTE_FUNCTION		   0x65
#define CEC_OP_UI_CMD_RESTORE_VOLUME_FUNCTION	   0x66
#define CEC_OP_UI_CMD_TUNE_FUNCTION		   0x67
#define CEC_OP_UI_CMD_SELECT_MEDIA_FUNCTION	   0x68
#define CEC_OP_UI_CMD_SELECT_AV_INPUT_FUNCTION	   0x69
#define CEC_OP_UI_CMD_SELECT_AUDIO_INPUT_FUNCTION  0x6A
#define CEC_OP_UI_CMD_POWER_TOGGLE_FUNCTION	   0x6B
#define CEC_OP_UI_CMD_POWER_OFF_FUNCTION	   0x6C
#define CEC_OP_UI_CMD_POWER_ON_FUNCTION		   0x6D
#define CEC_OP_UI_CMD_F1_BLUE			   0x71
#define CEC_OP_UI_CMD_F2_RED			   0x72
#define CEC_OP_UI_CMD_F3_GREEN			   0x73
#define CEC_OP_UI_CMD_F4_YELLOW			   0x74
#define CEC_OP_UI_CMD_F5			   0x75
#define CEC_OP_UI_CMD_DATA			   0x76

/* The frames waiting to go out, a frame is dropped when they are full */
#define CEC_TX_QUEUE_SIZE 4

struct cec_frame {
	uint8_t len;
	uint8_t data[HDMI_CEC_FRAME_SIZE];
};

struct cec_device {
	/* The name the TV shows for the input, 14 characters at most */
	const char *osd_name;
	uint16_t phys_addr;
	uint8_t log_addr;
	bool active_source;
	uint8_t last_key;
	/* The frames to send, cec_poll() sends them one after the other */
	struct cec_frame tx_queue[CEC_TX_QUEUE_SIZE];
	uint8_t tx_first;
	uint8_t tx_count;
	bool tx_busy; /* The first frame is going out */
	struct hdmi_cec_tx tx;
};

enum cec_event_type {
	CEC_EVENT_NONE,
	/* key holds the CEC_OP_UI_CMD_* */
	CEC_EVENT_KEY_PRESSED,
	/* key holds the key pressed last */
	CEC_EVENT_KEY_RELEASED,
	/* The TV asked the devices to go to standby */
	CEC_EVENT_STANDBY,
};

struct cec_event {
	enum cec_event_type type;
	uint8_t key;
	/* Logical address of the sender */
	uint8_t from;
};

/*
 * Start CEC after hdmi_connect(): read the physical address from the EDID,
 * claim a free playback address and report it. -1 when every playback
 * address is taken, the device then only receives broadcast frames. Call it
 * again after a replug, the address depends on the port of the TV.
 */
[[nodiscard]] int cec_init(struct cec_device *cec, const char *osd_name);
/*
 * Switch the TV on and to this input, it then forwards its remote keys. The
 * frames go out while cec_poll() runs.
 */
void cec_set_active_source(struct cec_device *cec);
/*
 * Send the queued frames and handle one received frame: answer the queries of
 * the TV and fill in the event for keys and standby, else its type is
 * CEC_EVENT_NONE. Call it often, a key press comes in a frame of its own. It
 * never waits for the bus.
 */
void cec_poll(struct cec_device *cec, struct cec_event *event);
/* A readable name for a CEC_OP_UI_CMD_*, "Unknown" for others */
const char *cec_ui_cmd_name(uint8_t cmd);

#endif
