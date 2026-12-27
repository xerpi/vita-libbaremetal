/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include "touch.h"
#include "syscon.h"
#include "libc.h"
#include "timer.h"
#include "utils.h"

#define TOUCH_RAW_ID_NONE      BIT(7)
#define TOUCH_RAW_PORT_REPORTS 10
/* A coordinate is 11 bits, its top 3 in the low bits of the high byte */
#define TOUCH_RAW_HI_MASK      0x7

/* Report config bits ORed into the max report count */
#define TOUCH_FRONT_REPORT_CFG	   0xE0
#define TOUCH_BACK_REPORT_CFG	   0xB0
#define TOUCH_BACK_REPORT_CFG_800A 0xD0
#define TOUCH_BACK_VENDOR_ID_800A  0x800A

/* Newer baryons report the panel firmware versions and take scan intervals */
#define TOUCH_BARYON_FW_VERSION 0x90002
/* From this baryon on, one command reports everything about both panels */
#define TOUCH_BARYON_INFO_EXT	0x1000600

/* The panels report product ID 0 until they are up, retry a few times */
#define TOUCH_INFO_TRIES    3
#define TOUCH_INFO_RETRY_MS 20

/* Reset pulse, then the time the panels need before they answer */
#define TOUCH_RESET_MS 1
#define TOUCH_START_MS 100

/* SYSCON_CMD_TOUCH_READ reply */
struct touch_raw_report {
	uint8_t id; /* TOUCH_RAW_ID_NONE when the slot is empty */
	uint8_t x_lo;
	uint8_t x_hi; /* TOUCH_RAW_HI_MASK */
	uint8_t y_lo;
	uint8_t y_hi; /* TOUCH_RAW_HI_MASK */
	uint8_t force;
};
static_assert(sizeof(struct touch_raw_report) == 6);

/* SYSCON_CMD_TOUCH_GET_DEVICE_INFO reply, big endian */
struct touch_device_info {
	uint16_t front_vendor_id;
	uint16_t front_product_id;
	uint16_t back_vendor_id;
	uint16_t back_product_id;
};
static_assert(sizeof(struct touch_device_info) == 8);

/* SYSCON_CMD_TOUCH_GET_DEVICE_INFO_EXT reply, front then back, big endian */
struct touch_port_info {
	uint16_t vendor_id;
	uint16_t product_id;
	uint16_t fw_version;
	uint8_t detail[2];
	uint16_t reserved;
};
static_assert(sizeof(struct touch_port_info) == 10);

static int touch_read_panel_info(struct touch_device *dev)
{
	struct touch_device_info info = {};
	uint16_t fw_version;
	int tries = TOUCH_INFO_TRIES;
	int ret;

	while ((ret = syscon_cmd(SYSCON_CMD_TOUCH_GET_DEVICE_INFO, nullptr, 0,
				 &info, sizeof(info))) == 0 &&
	       !(info.front_product_id && info.back_product_id) && --tries) {
		mdelay(TOUCH_INFO_RETRY_MS);
	}

	dev->front.info.vendor_id = bswap16(info.front_vendor_id);
	dev->front.info.product_id = bswap16(info.front_product_id);
	dev->back.info.vendor_id = bswap16(info.back_vendor_id);
	dev->back.info.product_id = bswap16(info.back_product_id);

	if (syscon_get_baryon_version() <= TOUCH_BARYON_FW_VERSION)
		return ret;

	/* Both replies are big endian */
	if (syscon_cmd(SYSCON_CMD_TOUCH_GET_FRONT_FW_VERSION, nullptr, 0,
		       &fw_version, sizeof(fw_version)) < 0) {
		return -1;
	}
	dev->front.info.fw_version = bswap16(fw_version);

	if (syscon_cmd(SYSCON_CMD_TOUCH_GET_BACK_FW_VERSION, nullptr, 0,
		       &fw_version, sizeof(fw_version)) < 0) {
		return -1;
	}
	dev->back.info.fw_version = bswap16(fw_version);

	return ret;
}

static int touch_read_panel_info_ext(struct touch_device *dev)
{
	struct touch_port_info info[2] = {};
	int tries = TOUCH_INFO_TRIES;
	int ret;

	while ((ret = syscon_cmd(SYSCON_CMD_TOUCH_GET_DEVICE_INFO_EXT, nullptr,
				 0, info, sizeof(info))) == 0 &&
	       !(info[0].product_id && info[1].product_id) && --tries) {
		mdelay(TOUCH_INFO_RETRY_MS);
	}

	dev->front.info.vendor_id = bswap16(info[0].vendor_id);
	dev->front.info.product_id = bswap16(info[0].product_id);
	dev->front.info.fw_version = bswap16(info[0].fw_version);
	dev->back.info.vendor_id = bswap16(info[1].vendor_id);
	dev->back.info.product_id = bswap16(info[1].product_id);
	dev->back.info.fw_version = bswap16(info[1].fw_version);

	return ret;
}

static uint32_t touch_parse_reports(const struct touch_raw_report *raw,
				    int count, struct touch_report *reports)
{
	uint32_t num = 0;
	int i;

	for (i = 0; i < count; i++) {
		if (raw[i].id & TOUCH_RAW_ID_NONE)
			continue;

		reports[num].id = raw[i].id;
		reports[num].force = raw[i].force;
		reports[num].x =
			raw[i].x_lo | ((raw[i].x_hi & TOUCH_RAW_HI_MASK) << 8);
		reports[num].y =
			raw[i].y_lo | ((raw[i].y_hi & TOUCH_RAW_HI_MASK) << 8);
		num++;
	}

	return num;
}

int touch_init(struct touch_device *dev)
{
	const uint32_t baryon_version = syscon_get_baryon_version();
	int ret = 0;

	*dev = (struct touch_device){};

	if (syscon_ctrl_device_reset(SYSCON_DEVICE_TOUCH, 0) < 0)
		ret = -1;
	mdelay(TOUCH_RESET_MS);
	if (syscon_ctrl_device_reset(SYSCON_DEVICE_TOUCH, 1) < 0)
		ret = -1;
	mdelay(TOUCH_START_MS);

	if ((baryon_version < TOUCH_BARYON_INFO_EXT
		     ? touch_read_panel_info(dev)
		     : touch_read_panel_info_ext(dev)) < 0) {
		ret = -1;
	}

	dev->front.report_cfg = TOUCH_FRONT_REPORT_CFG;
	if (dev->back.info.vendor_id == TOUCH_BACK_VENDOR_ID_800A)
		dev->back.report_cfg = TOUCH_BACK_REPORT_CFG_800A;
	else
		dev->back.report_cfg = TOUCH_BACK_REPORT_CFG;

	if (baryon_version > TOUCH_BARYON_FW_VERSION &&
	    touch_set_scan_interval(TOUCH_PORT_ALL, TOUCH_SCAN_INTERVAL_SLEEP,
				    TOUCH_SCAN_INTERVAL_SLEEP) < 0) {
		ret = -1;
	}

	return ret;
}

void touch_get_panel_info(const struct touch_device *dev, int port,
			  struct touch_panel_info *info)
{
	*info = port == TOUCH_PORT_BACK ? dev->back.info : dev->front.info;
}

int touch_configure(const struct touch_device *dev, int port_mask,
		    uint8_t max_report_front, uint8_t max_report_back)
{
	uint8_t params[4];
	uint8_t front_cfg, back_cfg;

	port_mask &= TOUCH_PORT_ALL;

	/* With both ports on only the back one gets its report config */
	front_cfg = port_mask == TOUCH_PORT_FRONT ? dev->front.report_cfg : 0;
	back_cfg = (port_mask & TOUCH_PORT_BACK) ? dev->back.report_cfg : 0;

	max_report_front = min(max_report_front, TOUCH_MAX_REPORT_FRONT);

	max_report_back = min(max_report_back, TOUCH_MAX_REPORT_BACK);

	params[0] = port_mask & 1;
	params[1] = front_cfg | max_report_front;
	params[2] = (port_mask >> 1) & 1;
	params[3] = back_cfg | max_report_back;

	return syscon_cmd(SYSCON_CMD_TOUCH_CONFIGURE, params, sizeof(params),
			  nullptr, 0);
}

int touch_set_scan_interval(int port_mask, uint8_t interval_front,
			    uint8_t interval_back)
{
	uint8_t params[8] = {};

	params[0] = port_mask & 1;
	params[1] = interval_front;
	params[4] = (port_mask >> 1) & 1;
	params[5] = interval_back;

	return syscon_cmd(SYSCON_CMD_TOUCH_SET_SCAN_INTERVAL, params,
			  sizeof(params), nullptr, 0);
}

int touch_read(int port_mask, struct touch_data *data)
{
	/* The reply holds the requested ports one after the other, front first */
	struct touch_raw_report raw[2][TOUCH_RAW_PORT_REPORTS];
	const struct touch_raw_report *back;
	uint8_t ports;

	/* SYSCON_CMD_TOUCH_READ itself reads both ports */
	if ((port_mask & TOUCH_PORT_ALL) == TOUCH_PORT_ALL)
		ports = 0;
	else
		ports = port_mask & TOUCH_PORT_ALL;

	data->num_front = 0;
	data->num_back = 0;

	/* An empty reply would read as touches in the corner */
	if (syscon_cmd(SYSCON_CMD_TOUCH_READ + ports, nullptr, 0, raw,
		       sizeof(raw)) < 0) {
		return -1;
	}

	if (port_mask & TOUCH_PORT_FRONT) {
		data->num_front = touch_parse_reports(
			raw[0], TOUCH_MAX_REPORT_FRONT, data->front);
	}

	back = (port_mask & TOUCH_PORT_FRONT) ? raw[1] : raw[0];
	if (port_mask & TOUCH_PORT_BACK) {
		data->num_back = touch_parse_reports(
			back, TOUCH_MAX_REPORT_BACK, data->back);
	}

	return 0;
}
