/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include "cec.h"
#include "hdmi.h"
#include "libc.h"
#include "utils.h"

/* The OSD name operand, 14 characters at most */
#define CEC_OSD_NAME_MAX 14

/* CEA extension block of the EDID and its HDMI vendor block */
#define CEC_EDID_EXT_COUNT	126
#define CEC_EDID_CEA_TAG	0x02
#define CEC_EDID_CEA_DTD_OFFSET 2
#define CEC_EDID_CEA_DATA_START 4
#define CEC_EDID_DB_TAG(b)	((b) >> 5)
#define CEC_EDID_DB_LEN(b)	((b) & 0x1F)
#define CEC_EDID_DB_TAG_VENDOR	3
#define CEC_EDID_HDMI_OUI	0x000C03
#define CEC_EDID_VSDB_PHYS_ADDR 4

static const char *const cec_ui_cmd_names[] = {
	[CEC_OP_UI_CMD_SELECT] = "Select",
	[CEC_OP_UI_CMD_UP] = "Up",
	[CEC_OP_UI_CMD_DOWN] = "Down",
	[CEC_OP_UI_CMD_LEFT] = "Left",
	[CEC_OP_UI_CMD_RIGHT] = "Right",
	[CEC_OP_UI_CMD_RIGHT_UP] = "Right up",
	[CEC_OP_UI_CMD_RIGHT_DOWN] = "Right down",
	[CEC_OP_UI_CMD_LEFT_UP] = "Left up",
	[CEC_OP_UI_CMD_LEFT_DOWN] = "Left down",
	[CEC_OP_UI_CMD_DEVICE_ROOT_MENU] = "Root menu",
	[CEC_OP_UI_CMD_DEVICE_SETUP_MENU] = "Setup menu",
	[CEC_OP_UI_CMD_CONTENTS_MENU] = "Contents menu",
	[CEC_OP_UI_CMD_FAVORITE_MENU] = "Favorite menu",
	[CEC_OP_UI_CMD_BACK] = "Back",
	[CEC_OP_UI_CMD_MEDIA_TOP_MENU] = "Media top menu",
	[CEC_OP_UI_CMD_MEDIA_CONTEXT_SENSITIVE_MENU] = "Media context menu",
	[CEC_OP_UI_CMD_NUMBER_ENTRY_MODE] = "Number entry mode",
	[CEC_OP_UI_CMD_NUMBER_11] = "11",
	[CEC_OP_UI_CMD_NUMBER_12] = "12",
	[CEC_OP_UI_CMD_NUMBER_0_OR_NUMBER_10] = "0",
	[CEC_OP_UI_CMD_NUMBER_1] = "1",
	[CEC_OP_UI_CMD_NUMBER_2] = "2",
	[CEC_OP_UI_CMD_NUMBER_3] = "3",
	[CEC_OP_UI_CMD_NUMBER_4] = "4",
	[CEC_OP_UI_CMD_NUMBER_5] = "5",
	[CEC_OP_UI_CMD_NUMBER_6] = "6",
	[CEC_OP_UI_CMD_NUMBER_7] = "7",
	[CEC_OP_UI_CMD_NUMBER_8] = "8",
	[CEC_OP_UI_CMD_NUMBER_9] = "9",
	[CEC_OP_UI_CMD_DOT] = "Dot",
	[CEC_OP_UI_CMD_ENTER] = "Enter",
	[CEC_OP_UI_CMD_CLEAR] = "Clear",
	[CEC_OP_UI_CMD_NEXT_FAVORITE] = "Next favorite",
	[CEC_OP_UI_CMD_CHANNEL_UP] = "Channel up",
	[CEC_OP_UI_CMD_CHANNEL_DOWN] = "Channel down",
	[CEC_OP_UI_CMD_PREVIOUS_CHANNEL] = "Previous channel",
	[CEC_OP_UI_CMD_SOUND_SELECT] = "Sound select",
	[CEC_OP_UI_CMD_INPUT_SELECT] = "Input select",
	[CEC_OP_UI_CMD_DISPLAY_INFORMATION] = "Info",
	[CEC_OP_UI_CMD_HELP] = "Help",
	[CEC_OP_UI_CMD_PAGE_UP] = "Page up",
	[CEC_OP_UI_CMD_PAGE_DOWN] = "Page down",
	[CEC_OP_UI_CMD_POWER] = "Power",
	[CEC_OP_UI_CMD_VOLUME_UP] = "Volume up",
	[CEC_OP_UI_CMD_VOLUME_DOWN] = "Volume down",
	[CEC_OP_UI_CMD_MUTE] = "Mute",
	[CEC_OP_UI_CMD_PLAY] = "Play",
	[CEC_OP_UI_CMD_STOP] = "Stop",
	[CEC_OP_UI_CMD_PAUSE] = "Pause",
	[CEC_OP_UI_CMD_RECORD] = "Record",
	[CEC_OP_UI_CMD_REWIND] = "Rewind",
	[CEC_OP_UI_CMD_FAST_FORWARD] = "Fast forward",
	[CEC_OP_UI_CMD_EJECT] = "Eject",
	[CEC_OP_UI_CMD_SKIP_FORWARD] = "Next",
	[CEC_OP_UI_CMD_SKIP_BACKWARD] = "Previous",
	[CEC_OP_UI_CMD_STOP_RECORD] = "Stop record",
	[CEC_OP_UI_CMD_PAUSE_RECORD] = "Pause record",
	[CEC_OP_UI_CMD_ANGLE] = "Angle",
	[CEC_OP_UI_CMD_SUB_PICTURE] = "Subtitles",
	[CEC_OP_UI_CMD_VIDEO_ON_DEMAND] = "Video on demand",
	[CEC_OP_UI_CMD_ELECTRONIC_PROGRAM_GUIDE] = "Guide",
	[CEC_OP_UI_CMD_TIMER_PROGRAMMING] = "Timer",
	[CEC_OP_UI_CMD_INITIAL_CONFIGURATION] = "Initial configuration",
	[CEC_OP_UI_CMD_SELECT_BROADCAST_TYPE] = "Broadcast type",
	[CEC_OP_UI_CMD_SELECT_SOUND_PRESENTATION] = "Sound presentation",
	[CEC_OP_UI_CMD_AUDIO_DESCRIPTION] = "Audio description",
	[CEC_OP_UI_CMD_INTERNET] = "Internet",
	[CEC_OP_UI_CMD_3D_MODE] = "3D mode",
	[CEC_OP_UI_CMD_PLAY_FUNCTION] = "Play function",
	[CEC_OP_UI_CMD_PAUSE_PLAY_FUNCTION] = "Pause play function",
	[CEC_OP_UI_CMD_RECORD_FUNCTION] = "Record function",
	[CEC_OP_UI_CMD_PAUSE_RECORD_FUNCTION] = "Pause record function",
	[CEC_OP_UI_CMD_STOP_FUNCTION] = "Stop function",
	[CEC_OP_UI_CMD_MUTE_FUNCTION] = "Mute function",
	[CEC_OP_UI_CMD_RESTORE_VOLUME_FUNCTION] = "Restore volume function",
	[CEC_OP_UI_CMD_TUNE_FUNCTION] = "Tune function",
	[CEC_OP_UI_CMD_SELECT_MEDIA_FUNCTION] = "Select media function",
	[CEC_OP_UI_CMD_SELECT_AV_INPUT_FUNCTION] = "Select input function",
	[CEC_OP_UI_CMD_SELECT_AUDIO_INPUT_FUNCTION] = "Select audio function",
	[CEC_OP_UI_CMD_POWER_TOGGLE_FUNCTION] = "Power toggle",
	[CEC_OP_UI_CMD_POWER_OFF_FUNCTION] = "Power off",
	[CEC_OP_UI_CMD_POWER_ON_FUNCTION] = "Power on",
	[CEC_OP_UI_CMD_F1_BLUE] = "Blue",
	[CEC_OP_UI_CMD_F2_RED] = "Red",
	[CEC_OP_UI_CMD_F3_GREEN] = "Green",
	[CEC_OP_UI_CMD_F4_YELLOW] = "Yellow",
	[CEC_OP_UI_CMD_F5] = "F5",
	[CEC_OP_UI_CMD_DATA] = "Data",
};

static const uint8_t cec_playback_addrs[] = {
	CEC_LOG_ADDR_PLAYBACK_1,
	CEC_LOG_ADDR_PLAYBACK_2,
	CEC_LOG_ADDR_PLAYBACK_3,
};

const char *cec_ui_cmd_name(uint8_t cmd)
{
	if (cmd < ARRAY_SIZE(cec_ui_cmd_names) && cec_ui_cmd_names[cmd])
		return cec_ui_cmd_names[cmd];
	return "Unknown";
}

/* Finish the frame going out, then start the next one */
static void cec_tx_step(struct cec_device *cec)
{
	const struct cec_frame *frame;

	if (cec->tx_busy) {
		if (hdmi_cec_transmit_poll(&cec->tx) == HDMI_CEC_TX_BUSY)
			return;
		cec->tx_busy = false;
		cec->tx_first = (cec->tx_first + 1) % CEC_TX_QUEUE_SIZE;
		cec->tx_count--;
	}

	while (cec->tx_count > 0) {
		frame = &cec->tx_queue[cec->tx_first];
		if (hdmi_cec_transmit_start(&cec->tx, frame->data,
					    frame->len) == 0) {
			cec->tx_busy = true;
			return;
		}
		cec->tx_first = (cec->tx_first + 1) % CEC_TX_QUEUE_SIZE;
		cec->tx_count--;
	}
}

/* Queue a frame, -1 when the queue is full */
static int cec_send(struct cec_device *cec, uint8_t to, const uint8_t *msg,
		    uint32_t len)
{
	struct cec_frame *frame;

	if (cec->tx_count == CEC_TX_QUEUE_SIZE || len + 1 > HDMI_CEC_FRAME_SIZE)
		return -1;

	frame = &cec->tx_queue[(cec->tx_first + cec->tx_count) %
			       CEC_TX_QUEUE_SIZE];
	frame->data[0] = cec->log_addr << 4 | to;
	memcpy(&frame->data[1], msg, len);
	frame->len = len + 1;
	cec->tx_count++;

	cec_tx_step(cec);
	return 0;
}

/* The physical address in the HDMI vendor block of a CEA extension */
static uint16_t cec_edid_phys_addr(void)
{
	uint8_t edid[HDMI_EDID_BLOCK_SIZE];
	uint32_t blocks, block, i, len;

	if (hdmi_read_edid_block(0, edid) != 0)
		return CEC_PHYS_ADDR_INVALID;
	blocks = edid[CEC_EDID_EXT_COUNT];

	for (block = 1; block <= blocks; block++) {
		if (hdmi_read_edid_block(block, edid) != 0 ||
		    edid[0] != CEC_EDID_CEA_TAG) {
			continue;
		}

		for (i = CEC_EDID_CEA_DATA_START;
		     i < edid[CEC_EDID_CEA_DTD_OFFSET] &&
		     i < HDMI_EDID_BLOCK_SIZE;
		     i += len + 1) {
			len = CEC_EDID_DB_LEN(edid[i]);
			if (CEC_EDID_DB_TAG(edid[i]) !=
				    CEC_EDID_DB_TAG_VENDOR ||
			    len < CEC_EDID_VSDB_PHYS_ADDR + 1 ||
			    i + CEC_EDID_VSDB_PHYS_ADDR + 1 >=
				    HDMI_EDID_BLOCK_SIZE) {
				continue;
			}
			if ((edid[i + 1] | edid[i + 2] << 8 |
			     edid[i + 3] << 16) != CEC_EDID_HDMI_OUI) {
				continue;
			}
			return edid[i + CEC_EDID_VSDB_PHYS_ADDR] << 8 |
			       edid[i + CEC_EDID_VSDB_PHYS_ADDR + 1];
		}
	}

	return CEC_PHYS_ADDR_INVALID;
}

static void cec_report_phys_addr(struct cec_device *cec)
{
	const uint8_t msg[] = {
		CEC_MSG_REPORT_PHYSICAL_ADDR,
		cec->phys_addr >> 8,
		cec->phys_addr & 0xFF,
		CEC_OP_PRIM_DEVTYPE_PLAYBACK,
	};

	cec_send(cec, CEC_LOG_ADDR_BROADCAST, msg, sizeof(msg));
}

static void cec_active_source(struct cec_device *cec)
{
	const uint8_t msg[] = {
		CEC_MSG_ACTIVE_SOURCE,
		cec->phys_addr >> 8,
		cec->phys_addr & 0xFF,
	};

	cec_send(cec, CEC_LOG_ADDR_BROADCAST, msg, sizeof(msg));
}

static void cec_osd_name(struct cec_device *cec, uint8_t to)
{
	uint8_t msg[1 + CEC_OSD_NAME_MAX] = { CEC_MSG_SET_OSD_NAME };
	uint32_t len = strlen(cec->osd_name);

	if (len > CEC_OSD_NAME_MAX)
		len = CEC_OSD_NAME_MAX;
	memcpy(&msg[1], cec->osd_name, len);

	cec_send(cec, to, msg, 1 + len);
}

static void cec_reply(struct cec_device *cec, uint8_t to, uint8_t opcode,
		      uint8_t operand)
{
	const uint8_t msg[] = { opcode, operand };

	cec_send(cec, to, msg, sizeof(msg));
}

static void cec_feature_abort(struct cec_device *cec, uint8_t to,
			      uint8_t opcode, uint8_t reason)
{
	const uint8_t msg[] = { CEC_MSG_FEATURE_ABORT, opcode, reason };

	cec_send(cec, to, msg, sizeof(msg));
}

int cec_init(struct cec_device *cec, const char *osd_name)
{
	uint32_t i;
	uint8_t poll;

	cec->osd_name = osd_name;
	cec->phys_addr = cec_edid_phys_addr();
	cec->log_addr = CEC_LOG_ADDR_UNREGISTERED;
	cec->active_source = false;
	cec->last_key = CEC_OP_UI_CMD_SELECT;
	cec->tx_first = 0;
	cec->tx_count = 0;
	cec->tx_busy = false;

	hdmi_cec_enable();

	/* An address is free when a poll of it is not acknowledged */
	for (i = 0; i < ARRAY_SIZE(cec_playback_addrs); i++) {
		poll = cec_playback_addrs[i] << 4 | cec_playback_addrs[i];
		if (hdmi_cec_transmit(&poll, 1) == -1) {
			cec->log_addr = cec_playback_addrs[i];
			break;
		}
	}
	if (cec->log_addr == CEC_LOG_ADDR_UNREGISTERED)
		return -1;

	hdmi_cec_set_logical_address(cec->log_addr);
	cec_report_phys_addr(cec);

	return 0;
}

void cec_set_active_source(struct cec_device *cec)
{
	const uint8_t msg[] = { CEC_MSG_IMAGE_VIEW_ON };

	cec_send(cec, CEC_LOG_ADDR_TV, msg, sizeof(msg));
	cec_active_source(cec);
	cec->active_source = true;
}

/* A source change, true when this device is the new one */
static bool cec_is_new_source(const struct cec_device *cec, const uint8_t *addr)
{
	return (addr[0] << 8 | addr[1]) == cec->phys_addr;
}

static void cec_route(struct cec_device *cec, const uint8_t *addr)
{
	const bool was_active = cec->active_source;

	cec->active_source = cec_is_new_source(cec, addr);
	if (cec->active_source && !was_active)
		cec_active_source(cec);
}

bool cec_poll(struct cec_device *cec, struct cec_event *event)
{
	uint8_t frame[HDMI_CEC_FRAME_SIZE];
	uint8_t from, to, opcode;
	int len;

	event->type = CEC_EVENT_NONE;

	cec_tx_step(cec);
	len = hdmi_cec_receive(frame);

	/* A frame without an opcode is a poll, the engine answered it */
	if (len < 2)
		return false;

	from = frame[0] >> 4;
	to = frame[0] & 0x0F;
	opcode = frame[1];
	event->from = from;

	switch (opcode) {
	case CEC_MSG_USER_CONTROL_PRESSED:
		if (len < 3)
			return false;
		cec->last_key = frame[2];
		event->type = CEC_EVENT_KEY_PRESSED;
		event->key = frame[2];
		return true;
	case CEC_MSG_USER_CONTROL_RELEASED:
		event->type = CEC_EVENT_KEY_RELEASED;
		event->key = cec->last_key;
		return true;
	case CEC_MSG_STANDBY:
		cec->active_source = false;
		event->type = CEC_EVENT_STANDBY;
		return true;
	case CEC_MSG_GIVE_DEVICE_POWER_STATUS:
		cec_reply(cec, from, CEC_MSG_REPORT_POWER_STATUS,
			  CEC_OP_POWER_STATUS_ON);
		return false;
	case CEC_MSG_GET_CEC_VERSION:
		cec_reply(cec, from, CEC_MSG_CEC_VERSION,
			  CEC_OP_CEC_VERSION_1_4);
		return false;
	case CEC_MSG_GIVE_PHYSICAL_ADDR:
		cec_report_phys_addr(cec);
		return false;
	case CEC_MSG_GIVE_OSD_NAME:
		cec_osd_name(cec, from);
		return false;
	case CEC_MSG_MENU_REQUEST:
		cec_reply(cec, from, CEC_MSG_MENU_STATUS,
			  CEC_OP_MENU_STATE_ACTIVATED);
		return false;
	case CEC_MSG_REQUEST_ACTIVE_SOURCE:
		if (cec->active_source)
			cec_active_source(cec);
		return false;
	/* The TV switched to an input, take over when it is this one */
	case CEC_MSG_SET_STREAM_PATH:
	case CEC_MSG_ROUTING_INFORMATION:
		if (len >= 4)
			cec_route(cec, &frame[2]);
		return false;
	case CEC_MSG_ROUTING_CHANGE:
		if (len >= 6)
			cec_route(cec, &frame[4]);
		return false;
	case CEC_MSG_ACTIVE_SOURCE:
		if (len >= 4)
			cec->active_source = cec_is_new_source(cec, &frame[2]);
		return false;
	case CEC_MSG_FEATURE_ABORT:
		return false;
	}

	/* Directed messages this device does not handle get an answer */
	if (to != CEC_LOG_ADDR_BROADCAST) {
		cec_feature_abort(cec, from, opcode,
				  opcode == CEC_MSG_ABORT
					  ? CEC_OP_ABORT_REFUSED
					  : CEC_OP_ABORT_UNRECOGNIZED_OP);
	}

	return false;
}
