/* SPDX-License-Identifier: MIT */
#include <stddef.h>
#include "ctrl.h"
#include "syscon.h"
#include "libc.h"
#include "utils.h"

// Packet 0x101 is 10 bytes long
// Packet 0x104 is 14 bytes long, includes arrows pressure

/* Reply bits that read 0 while the button is held */
#define CTRL_BUTTONS_ACTIVE_LOW 0x04037FFF

void ctrl_read(struct ctrl_data *data)
{
	uint8_t reply[10];

	syscon_cmd(SYSCON_CMD_CTRL_READ, nullptr, 0, reply, sizeof(reply));

	data->buttons = (reply[0] | (reply[1] << 8) | (reply[2] << 16) |
			 (reply[3] << 24)) ^
			CTRL_BUTTONS_ACTIVE_LOW;
	data->lx = reply[4];
	data->ly = reply[5];
	data->rx = reply[6];
	data->ry = reply[7];
}

void ctrl_set_analog_sampling(bool enable)
{
	uint8_t param;

	if (enable) {
		if (syscon_get_baryon_version() < 0x90202)
			param = 1;
		else
			param = 3;
	} else {
		param = 0;
	}

	syscon_cmd(SYSCON_CMD_CTRL_SET_ANALOG_SAMPLING, &param, sizeof(param),
		   nullptr, 0);
}
