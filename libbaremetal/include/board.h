/* SPDX-License-Identifier: MIT */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>
#include "audio.h"
#include "display.h"
#include "lcd.h"
#include "motion.h"
#include "msif.h"
#include "sdif.h"
#include "usb_phy.h"

struct kbl_param;

/*
 * What the board has and how it is wired, in the terms of the driver that
 * uses each part, like the nodes of a device tree. The drivers take these
 * values as they are. Only board.c knows which models they belong to.
 */
struct board {
	enum display_type display; /* What display_init() starts */
	enum audio_type audio;	   /* What audio_init() starts */
	bool has_battery;
	uint8_t i2c_speed; /* SPEED register of the I2C controllers */
	enum motion_sensor motion;
	struct msif_config msif;
	struct sdif_slot sdif[SDIF_HOST__MAX];
	struct usb_phy_info usb_phy[USB_PHY_BUS_COUNT];
	/* Only used on a board with an LCD */
	struct lcd_backlight_info lcd_backlight;
};

/*
 * Find out which board this is from the boot parameters and describe it. Call
 * it before any driver, it also runs sysroot_init().
 */
void board_init(const struct kbl_param *kbl_param);
/* The description, valid after board_init() */
const struct board *board_get(void);

#endif
