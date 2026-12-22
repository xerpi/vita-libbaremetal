/* SPDX-License-Identifier: MIT */
#ifndef TOUCH_H
#define TOUCH_H

#include <stdint.h>

#define TOUCH_PORT_FRONT (1 << 0)
#define TOUCH_PORT_BACK	 (1 << 1)
#define TOUCH_PORT_ALL	 (TOUCH_PORT_FRONT | TOUCH_PORT_BACK)

#define TOUCH_MAX_REPORT_FRONT 6
#define TOUCH_MAX_REPORT_BACK  4

struct touch_report {
	uint8_t id;
	uint8_t force;
	uint16_t x;
	uint16_t y;
};

struct touch_data {
	uint32_t num_front;
	uint32_t num_back;
	struct touch_report front[TOUCH_MAX_REPORT_FRONT];
	struct touch_report back[TOUCH_MAX_REPORT_BACK];
};

struct touch_panel_info {
	uint16_t vendor_id;
	uint16_t product_id;
	uint16_t fw_version; /* 0 when the baryon cannot report it */
};

/* One touch panel, as touch_init() found it */
struct touch_port {
	struct touch_panel_info info;
	uint8_t report_cfg; /* ORed into its max report count */
};

/* The two touch panels, touch_init() fills it in */
struct touch_device {
	struct touch_port front;
	struct touch_port back;
};

/* Reset the panels, read their info and turn the force levels off */
/*
 * The functions below that return an int return 0, or -1 when syscon does not
 * answer or refuses. touch_init() still does all of its steps then.
 */
[[nodiscard]] int touch_init(struct touch_device *dev);
/* port is TOUCH_PORT_FRONT or TOUCH_PORT_BACK */
void touch_get_panel_info(const struct touch_device *dev, int port,
			  struct touch_panel_info *info);
[[nodiscard]] int touch_configure(const struct touch_device *dev, int port_mask,
				  uint8_t max_report_front,
				  uint8_t max_report_back);
[[nodiscard]] int touch_set_force_level(int port_mask, uint8_t level_front,
					uint8_t level_back);
/* A failed read gives no touches */
[[nodiscard]] int touch_read(int port_mask, struct touch_data *data);

#endif
