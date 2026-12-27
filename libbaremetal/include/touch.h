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

/*
 * The controllers of the Vita 1000 have the object table of an Atmel maXTouch, see
 * atmel_mxt_ts.c of Linux. Its family and variant are in vendor_id, version and build
 * in product_id.
 */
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

/*
 * Values of touch_set_scan_interval(), the pause between two scans of a panel. Against
 * sleep both panels together take 2.5 mA with 128, 5 mA with 32, 10 mA with 8 and 21.5 mA
 * with no pause, and also more when they are held in reset (measured on a Vita 1000).
 */
#define TOUCH_SCAN_INTERVAL_SLEEP    0 /* No scans at all */
#define TOUCH_SCAN_INTERVAL_NO_PAUSE 0xFF

/*
 * The functions below that return an int return 0, or -1 when syscon does not
 * answer or refuses. touch_init() still does all of its steps then.
 */

/*
 * Resets the panels, reads their info and puts them to sleep. The reset brings back 8
 * touches and no pause.
 */
[[nodiscard]] int touch_init(struct touch_device *dev);
/* port is TOUCH_PORT_FRONT or TOUCH_PORT_BACK */
void touch_get_panel_info(const struct touch_device *dev, int port,
			  struct touch_panel_info *info);
/*
 * Turns the ports of port_mask on and the other ones off. The most touches of a port are
 * only taken when it was off before.
 */
[[nodiscard]] int touch_configure(const struct touch_device *dev, int port_mask,
				  uint8_t max_report_front,
				  uint8_t max_report_back);
[[nodiscard]] int touch_set_scan_interval(int port_mask, uint8_t interval_front,
					  uint8_t interval_back);
/*
 * A failed read gives no touches. Read about every 16 ms: reads 11 ms apart or less give
 * the same touches again for as long as they go on, and with no pause between the scans
 * there are about 65 new positions a second (measured on a Vita 1000).
 */
[[nodiscard]] int touch_read(int port_mask, struct touch_data *data);

#endif
