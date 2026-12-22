/* SPDX-License-Identifier: MIT */
#include "usb_phy.h"
#include "board.h"
#include "gpio.h"
#include "pervasive.h"
#include "utils.h"

bool usb_phy_has_device_port(int bus)
{
	return board_get()->usb_phy[bus].has_device_port;
}

void usb_phy_init(struct usb_phy *phy, int bus, enum usb_phy_mode mode)
{
	const struct usb_phy_info *info = &board_get()->usb_phy[bus];

	phy->bus = bus;
	phy->info = info;

	/* A host has no use for the pins of the device side */
	if (info->has_detect && mode == USB_PHY_MODE_DEVICE) {
		gpio_set_port_mode(info->detect_gpio_bus, info->power_gpio_port,
				   GPIO_PORT_MODE_INPUT);
		gpio_set_port_mode(info->detect_gpio_bus, info->host_gpio_port,
				   GPIO_PORT_MODE_INPUT);
	}
	if (info->has_bus_reset && mode == USB_PHY_MODE_DEVICE) {
		gpio_set_port_mode(info->bus_reset_gpio_bus,
				   info->bus_reset_gpio_port,
				   GPIO_PORT_MODE_OUTPUT);
		usb_phy_set_bus_reset(phy, false);
	}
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
	const struct usb_phy_info *info = phy->info;

	if (!info->has_switch)
		return;

	if (connect)
		gpio_port_set(info->switch_gpio_bus, info->switch_gpio_port);
	else
		gpio_port_clear(info->switch_gpio_bus, info->switch_gpio_port);
}

bool usb_phy_connector_powered(const struct usb_phy *phy)
{
	const struct usb_phy_info *info = phy->info;

	return !info->has_detect || gpio_port_read(info->detect_gpio_bus,
						   info->power_gpio_port) == 0;
}

bool usb_phy_connector_has_host(const struct usb_phy *phy)
{
	const struct usb_phy_info *info = phy->info;

	return !info->has_detect ||
	       gpio_port_read(info->detect_gpio_bus, info->host_gpio_port) != 0;
}

void usb_phy_set_bus_reset(const struct usb_phy *phy, bool active)
{
	const struct usb_phy_info *info = phy->info;

	if (!info->has_bus_reset)
		return;

	if (active) {
		gpio_port_set(info->bus_reset_gpio_bus,
			      info->bus_reset_gpio_port);
	} else {
		gpio_port_clear(info->bus_reset_gpio_bus,
				info->bus_reset_gpio_port);
	}
}
