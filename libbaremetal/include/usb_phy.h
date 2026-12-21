/* SPDX-License-Identifier: MIT */
#ifndef USB_PHY_H
#define USB_PHY_H

#include <stdbool.h>
#include <stdint.h>
#include "gpio.h"

/*
 * The SoC has 3 USB buses. Each one has a single PHY and a single port, and
 * two controllers sit behind the PHY:
 *
 *   - an EHCI host controller with its OHCI companion, see ehci.h
 *   - a device controller on buses 1 and 2, see udc.h
 *
 * Only one of them drives the PHY at a time. The mode register of the bus
 * picks which one, see usb_phy_set_mode(), and a parked bus goes back to
 * the device controller. Both controllers share the reset and clock bit of
 * the PHY, see pervasive_usb_clock_enable().
 *
 * What the buses are wired to:
 *
 *   bus 0: the accessory port of the handhelds
 *   bus 2: the USB port of the handhelds, the multi connector or the micro
 *          USB port depending on the model, see sysroot_get_multi_connector().
 *          The PSTV has a high speed device on it instead.
 *
 * The board can put more around the PHY, and this module knows it from the
 * model: a switch between the connector data lines and the PHY, and PHY
 * settings for each mode. VBUS for a host comes from syscon, see
 * syscon_acc_usb_set_power().
 */

/* Which controller drives the PHY of a bus */
enum usb_phy_mode {
	USB_PHY_MODE_DEVICE,
	USB_PHY_MODE_HOST,
};

/*
 * What the board puts around the PHY of a USB bus, like the properties of a
 * PHY node in a device tree. usb_phy_init() fills it in from the model, the
 * controller drivers only use it through the functions below.
 */
struct usb_phy_info {
	/*
	 * A switch between the connector data lines and the PHY, kept open
	 * until the PHY is up
	 */
	bool has_switch;
	enum gpio_bus switch_gpio_bus;
	int switch_gpio_port; /* High connects */
	/* The two PHY config registers, see pervasive_usb_set_phy_config() */
	bool has_tuning;
	uint32_t tuning[2][2]; /* By enum usb_phy_mode, then config 0 and 1 */
};

/* The PHY of one bus, kept by the controller driver that uses it */
struct usb_phy {
	int bus;
	struct usb_phy_info info;
};

/*
 * Find what the board has on the PHY of bus, open its switch and tune it for
 * mode. The controller driver calls it once, before it powers the bus up.
 */
void usb_phy_init(struct usb_phy *phy, int bus, enum usb_phy_mode mode);
/*
 * Connect the PHY to the device controller or to the host controller. Call
 * it with both controllers held in reset. It does not change the tuning.
 */
void usb_phy_set_mode(const struct usb_phy *phy, enum usb_phy_mode mode);
/*
 * Park the bus: both controllers in reset with their clocks off, the PHY out
 * of reset and back on the device controller. The state udc and ehci leave
 * a bus in when they take it down.
 */
void usb_phy_park(const struct usb_phy *phy);
/*
 * Close the switch once the PHY is ready, which puts the device or the host
 * on the connector, or open it again. Nothing to do without a switch.
 */
void usb_phy_connect(const struct usb_phy *phy, bool connect);

#endif
