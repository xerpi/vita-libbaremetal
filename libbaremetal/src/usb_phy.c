/* SPDX-License-Identifier: MIT */
#include "usb_phy.h"
#include "gpio.h"
#include "pervasive.h"
#include "sysroot.h"
#include "utils.h"

/* The USB port of the handhelds goes to this bus */
#define USB_PHY_MULTI_CONNECTOR_BUS 2
/* High, the multi connector data lines go to the PHY */
#define USB_PHY_SWITCH_GPIO1	    3

/*
 * PHY settings the Vita 2000 boards need in each mode. Host mode writes 0
 * to both, so nothing of device mode stays.
 */
#define USB_PHY_VITA2K_DEVICE_CONFIG0 0x80C47064
#define USB_PHY_VITA2K_DEVICE_CONFIG1 0x18
#define USB_PHY_VITA2K_HOST_CONFIG0   0
#define USB_PHY_VITA2K_HOST_CONFIG1   0

/* The board description of the PHY of a bus, from the model */
static void usb_phy_get_info(int bus, struct usb_phy_info *info)
{
	const bool multi_connector = bus == USB_PHY_MULTI_CONNECTOR_BUS;

	if (multi_connector &&
	    sysroot_get_multi_connector() != SYSROOT_MULTI_CONNECTOR_NONE) {
		info->has_switch = true;
		info->switch_gpio_bus = GPIO_BUS_1;
		info->switch_gpio_port = USB_PHY_SWITCH_GPIO1;
	} else {
		info->has_switch = false;
		info->switch_gpio_bus = GPIO_BUS_0;
		info->switch_gpio_port = 0;
	}

	if (multi_connector && sysroot_model_is_vita2k()) {
		info->has_tuning = true;
		info->tuning[USB_PHY_MODE_DEVICE][0] =
			USB_PHY_VITA2K_DEVICE_CONFIG0;
		info->tuning[USB_PHY_MODE_DEVICE][1] =
			USB_PHY_VITA2K_DEVICE_CONFIG1;
		info->tuning[USB_PHY_MODE_HOST][0] =
			USB_PHY_VITA2K_HOST_CONFIG0;
		info->tuning[USB_PHY_MODE_HOST][1] =
			USB_PHY_VITA2K_HOST_CONFIG1;
	} else {
		info->has_tuning = false;
		for (size_t mode = 0; mode < ARRAY_SIZE(info->tuning); mode++) {
			info->tuning[mode][0] = 0;
			info->tuning[mode][1] = 0;
		}
	}
}

void usb_phy_init(struct usb_phy *phy, int bus, enum usb_phy_mode mode)
{
	const struct usb_phy_info *info = &phy->info;

	phy->bus = bus;
	usb_phy_get_info(bus, &phy->info);

	if (info->has_switch) {
		gpio_set_port_mode(info->switch_gpio_bus,
				   info->switch_gpio_port,
				   GPIO_PORT_MODE_OUTPUT);
		gpio_port_clear(info->switch_gpio_bus, info->switch_gpio_port);
	}
	if (info->has_tuning) {
		pervasive_usb_set_phy_config(bus, info->tuning[mode][0],
					     info->tuning[mode][1]);
	}
}

void usb_phy_set_mode(const struct usb_phy *phy, enum usb_phy_mode mode)
{
	pervasive_usb_set_mode(phy->bus, mode == USB_PHY_MODE_HOST
						 ? PERVASIVE_USB_MODE_HOST
						 : PERVASIVE_USB_MODE_DEVICE);
}

void usb_phy_park(const struct usb_phy *phy)
{
	pervasive_usb_reset_enable(phy->bus, PERVASIVE_USB_ALL);
	pervasive_usb_clock_disable(phy->bus, PERVASIVE_USB_ALL);
	usb_phy_set_mode(phy, USB_PHY_MODE_DEVICE);
	pervasive_usb_reset_disable(phy->bus, PERVASIVE_USB_PHY);
	pervasive_usb_set_port_control(phy->bus,
				       PERVASIVE_USB_PORT_CONTROL_PARKED);
}

void usb_phy_connect(const struct usb_phy *phy, bool connect)
{
	const struct usb_phy_info *info = &phy->info;

	if (!info->has_switch)
		return;

	if (connect)
		gpio_port_set(info->switch_gpio_bus, info->switch_gpio_port);
	else
		gpio_port_clear(info->switch_gpio_bus, info->switch_gpio_port);
}
