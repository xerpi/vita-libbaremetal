/* SPDX-License-Identifier: MIT */
#include "board.h"
#include "sysroot.h"

/* I2C speeds: models before the Vita 2000 and from it on */
#define BOARD_I2C_SPEED_EARLY 5
#define BOARD_I2C_SPEED_LATE  4

static struct board board;

void board_init(const struct kbl_param *kbl_param)
{
	sysroot_init(kbl_param);

	const bool vita2k_or_later = sysroot_model_is_vita2k_or_later();

	board = (struct board){
		.i2c_speed = vita2k_or_later ? BOARD_I2C_SPEED_LATE
					     : BOARD_I2C_SPEED_EARLY,
	};
}

const struct board *board_get(void)
{
	return &board;
}
