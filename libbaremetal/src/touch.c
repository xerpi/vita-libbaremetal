#include <stddef.h>
#include "touch.h"
#include "syscon.h"
#include "libc.h"
#include "utils.h"

/* SYSCON_CMD_TOUCH_READ reply */
struct touch_raw_report {
	uint8_t id; /* TOUCH_RAW_ID_NONE when the slot is empty */
	uint8_t x_lo;
	uint8_t x_hi; /* bits 0 to 2 */
	uint8_t y_lo;
	uint8_t y_hi; /* bits 0 to 2 */
	uint8_t force;
};
static_assert(sizeof(struct touch_raw_report) == 6);

#define TOUCH_RAW_ID_NONE      BIT(7)
#define TOUCH_RAW_PORT_REPORTS 10

struct touch_raw_data {
	struct touch_raw_report front[TOUCH_RAW_PORT_REPORTS];
	struct touch_raw_report back[TOUCH_RAW_PORT_REPORTS];
};
static_assert(sizeof(struct touch_raw_data) == 120);

static uint16_t g_front_vendor_id;
static uint16_t g_front_fw_version;
static uint16_t g_front_unk1;
static uint8_t g_front_unk2;
static uint8_t g_front_unk3;
static uint16_t g_back_vendor_id;
static uint16_t g_back_fw_version;
static uint16_t g_back_unk1;
static uint8_t g_back_unk2;
static uint8_t g_back_unk3;
static uint8_t g_front_vendor_id_non_dependant;
static uint8_t g_back_vendor_id_dependant;
static int g_syscon_hw_version_dependant;

/* SYSCON_CMD_TOUCH_GET_DEVICE_INFO reply, big endian */
struct touch_device_info {
	uint16_t front_vendor_id;
	uint16_t front_fw_version;
	uint16_t back_vendor_id;
	uint16_t back_fw_version;
};
static_assert(sizeof(struct touch_device_info) == 8);

/* SYSCON_CMD_TOUCH_GET_DEVICE_INFO_EXT reply, front then back, big endian */
struct touch_port_info {
	uint16_t vendor_id;
	uint16_t fw_version;
	uint16_t unk1;
	uint8_t unk2;
	uint8_t unk3;
	uint16_t reserved;
};
static_assert(sizeof(struct touch_port_info) == 10);

static void touch_read_panel_info_1(void)
{
	struct touch_device_info info;
	uint16_t unk;

	syscon_cmd(SYSCON_CMD_TOUCH_GET_DEVICE_INFO, nullptr, 0, &info,
		   sizeof(info));

	g_front_vendor_id = bswap16(info.front_vendor_id);
	g_front_fw_version = bswap16(info.front_fw_version);
	g_back_vendor_id = bswap16(info.back_vendor_id);
	g_back_fw_version = bswap16(info.back_fw_version);

	if (syscon_get_baryon_version() > 0x90002) {
		syscon_cmd(SYSCON_CMD_TOUCH_GET_FRONT_UNK, nullptr, 0, &unk,
			   sizeof(unk));
		g_front_unk1 = bswap16(unk);

		syscon_cmd(SYSCON_CMD_TOUCH_GET_BACK_UNK, nullptr, 0, &unk,
			   sizeof(unk));
		g_back_unk1 = bswap16(unk);
	}
}

static void touch_read_panel_info_2(void)
{
	struct touch_port_info info[2];

	syscon_cmd(SYSCON_CMD_TOUCH_GET_DEVICE_INFO_EXT, nullptr, 0, info,
		   sizeof(info));

	g_front_vendor_id = bswap16(info[0].vendor_id);
	g_front_fw_version = bswap16(info[0].fw_version);
	g_front_unk1 = bswap16(info[0].unk1);
	g_front_unk2 = info[0].unk2;
	g_front_unk3 = info[0].unk3;
	g_back_vendor_id = bswap16(info[1].vendor_id);
	g_back_fw_version = bswap16(info[1].fw_version);
	g_back_unk1 = bswap16(info[1].unk1);
	g_back_unk2 = info[1].unk2;
	g_back_unk3 = info[1].unk3;
}

void touch_init(void)
{
	uint32_t baryon_version = syscon_get_baryon_version();

	//syscon_ctrl_device_reset(0xC, 0);
	//delay(1s)
	syscon_ctrl_device_reset(0xC, 1);

	if (baryon_version < 0x1000600) {
		touch_read_panel_info_1();
	} else {
		touch_read_panel_info_2();
	}

	g_front_vendor_id_non_dependant = 0xe0;
	if (g_back_vendor_id == 0x800a)
		g_back_vendor_id_dependant = 0xd0;
	else
		g_back_vendor_id_dependant = 0xb0;

	if (baryon_version > 0x90002)
		touch_set_sampling_cycle(TOUCH_PORT_FRONT | TOUCH_PORT_BACK, 0,
					 0);

	if (syscon_get_hardware_info() & 0x10000)
		g_syscon_hw_version_dependant = 0;
	else
		g_syscon_hw_version_dependant = 1;
}

void touch_configure(int port_mask, uint8_t max_report_front,
		     uint8_t max_report_back)
{
	uint8_t params[4];
	uint8_t front_cfg, back_cfg;

	port_mask &= 3;

	if (port_mask == 0) {
		front_cfg = 0;
		back_cfg = 0;
	} else {
		if ((port_mask == 2) || (port_mask == 3)) {
			front_cfg = 0;
			back_cfg = g_back_vendor_id_dependant;
		} else if (port_mask == 1) {
			front_cfg = g_front_vendor_id_non_dependant;
			back_cfg = 0;
		} else {
			front_cfg = 0;
			back_cfg = 0;
		}
	}

	if (max_report_front > TOUCH_MAX_REPORT_FRONT)
		max_report_front = TOUCH_MAX_REPORT_FRONT;

	if (max_report_back > TOUCH_MAX_REPORT_BACK)
		max_report_back = TOUCH_MAX_REPORT_BACK;

	params[0] = port_mask & 1;
	params[1] = front_cfg | max_report_front;
	params[2] = (port_mask >> 1) & 1;
	params[3] = back_cfg | max_report_back;

	syscon_cmd(SYSCON_CMD_TOUCH_CONFIGURE, params, sizeof(params), nullptr,
		   0);
}

void touch_set_sampling_cycle(int port_mask, uint8_t cycles_front,
			      uint8_t cycles_back)
{
	uint8_t params[8] = {};

	params[0] = port_mask & 1;
	params[1] = cycles_front;
	params[4] = (port_mask >> 1) & 1;
	params[5] = cycles_back;

	syscon_cmd(SYSCON_CMD_TOUCH_SET_SAMPLING_CYCLE, params, sizeof(params),
		   nullptr, 0);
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
		reports[num].x = raw[i].x_lo | ((raw[i].x_hi & 7) << 8);
		reports[num].y = raw[i].y_lo | ((raw[i].y_hi & 7) << 8);
		num++;
	}

	return num;
}

void touch_read(int port_mask, struct touch_data *data)
{
	static struct touch_raw_data raw;
	uint8_t ports;

	if ((port_mask & 3) == 3)
		ports = 0;
	else
		ports = port_mask & 3;

	syscon_cmd(SYSCON_CMD_TOUCH_READ + ports, nullptr, 0, &raw,
		   sizeof(raw));

	data->num_front = 0;
	if (port_mask & TOUCH_PORT_FRONT)
		data->num_front = touch_parse_reports(
			raw.front, TOUCH_MAX_REPORT_FRONT, data->front);

	data->num_back = 0;
	if (port_mask & TOUCH_PORT_BACK)
		data->num_back = touch_parse_reports(
			raw.back, TOUCH_MAX_REPORT_BACK, data->back);
}
