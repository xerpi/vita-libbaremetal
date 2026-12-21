/* SPDX-License-Identifier: MIT */
#ifndef USB_PHY_H
#define USB_PHY_H

#include <stdbool.h>
#include <stdint.h>
#include "gpio.h"

/* Which controller drives the PHY of a bus */
enum usb_phy_mode {
	USB_PHY_MODE_DEVICE,
	USB_PHY_MODE_HOST,
};

/*
 * What the board puts around the PHY of a USB bus, like the properties of a
 * PHY node in a device tree. usb_phy_init() fills it in from the model.
 */
struct usb_phy_info {
	/* A switch between the connector data lines and the PHY */
	bool has_switch;
	enum gpio_bus switch_gpio_bus;
	int switch_gpio_port; /* High connects */
	/* Settings the PHY needs for each mode */
	bool has_tuning;
	uint32_t tuning[2][2]; /* By enum usb_phy_mode, then config 0 and 1 */
};

struct usb_phy {
	int bus;
	struct usb_phy_info info;
};

/*
 * Find what the board has on the PHY of bus, open its switch and tune it for
 * mode. Before the controller comes up.
 */
void usb_phy_init(struct usb_phy *phy, int bus, enum usb_phy_mode mode);
/*
 * Hand the PHY to the device controller or to the host controller. A parked
 * bus goes back to the device controller.
 */
void usb_phy_set_mode(const struct usb_phy *phy, enum usb_phy_mode mode);
/* Close the switch once the PHY is ready, or open it again */
void usb_phy_connect(const struct usb_phy *phy, bool connect);

#endif
