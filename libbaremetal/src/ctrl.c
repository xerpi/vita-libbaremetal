/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include "ctrl.h"
#include "syscon.h"
#include "libc.h"
#include "utils.h"

/*
 * The SYSCON_CMD_CTRL_READ reply: the buttons, 32 bits little endian, then
 * the sticks. Command 0x104 replies 14 bytes and adds the arrow pressure.
 */
#define CTRL_REPLY_SIZE	   10
#define CTRL_REPLY_BUTTONS 0
#define CTRL_REPLY_LX	   4
#define CTRL_REPLY_LY	   5
#define CTRL_REPLY_RX	   6
#define CTRL_REPLY_RY	   7

/* Reply bits that read 0 while the button is held */
#define CTRL_BUTTONS_ACTIVE_LOW 0x04037FFF

/*
 * What SYSCON_CMD_CTRL_SET_ANALOG_SAMPLING takes. Baryon versions from
 * CTRL_SAMPLING_ON_LATE_BARYON take CTRL_SAMPLING_ON_LATE to turn it on.
 */
#define CTRL_SAMPLING_OFF	     0
#define CTRL_SAMPLING_ON	     1
#define CTRL_SAMPLING_ON_LATE	     3
#define CTRL_SAMPLING_ON_LATE_BARYON 0x90202

#define CTRL_STICK_CENTER 0x80

int ctrl_read(struct ctrl_data *data)
{
	uint8_t reply[CTRL_REPLY_SIZE];

	/* The buttons are active low, an empty reply would press them all */
	if (syscon_cmd(SYSCON_CMD_CTRL_READ, nullptr, 0, reply, sizeof(reply)) <
	    0) {
		*data = (struct ctrl_data){
			.lx = CTRL_STICK_CENTER,
			.ly = CTRL_STICK_CENTER,
			.rx = CTRL_STICK_CENTER,
			.ry = CTRL_STICK_CENTER,
		};
		return -1;
	}

	data->buttons = le_u32_load(reply + CTRL_REPLY_BUTTONS) ^
			CTRL_BUTTONS_ACTIVE_LOW;
	data->lx = reply[CTRL_REPLY_LX];
	data->ly = reply[CTRL_REPLY_LY];
	data->rx = reply[CTRL_REPLY_RX];
	data->ry = reply[CTRL_REPLY_RY];

	return 0;
}

int ctrl_set_analog_sampling(bool enable)
{
	uint8_t param;

	if (!enable)
		param = CTRL_SAMPLING_OFF;
	else if (syscon_get_baryon_version() < CTRL_SAMPLING_ON_LATE_BARYON)
		param = CTRL_SAMPLING_ON;
	else
		param = CTRL_SAMPLING_ON_LATE;

	return syscon_cmd(SYSCON_CMD_CTRL_SET_ANALOG_SAMPLING, &param,
			  sizeof(param), nullptr, 0);
}
