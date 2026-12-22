/* SPDX-License-Identifier: MIT */
#include "board.h"
#include "syscon.h"
#include "sysroot.h"

/* I2C speeds: models before the Vita 2000 and from it on */
#define BOARD_I2C_SPEED_EARLY 5
#define BOARD_I2C_SPEED_LATE  4

static struct board board;

/* The late Vita 2000 boards have the sensor itself on the SPI bus */
static enum motion_sensor board_motion_sensor(void)
{
	const uint32_t model =
		sysroot_get_hardware_info() & SYSCON_HARDWARE_INFO_MODEL_MASK;

	return model == SYSCON_HARDWARE_INFO_MODEL_VITA2K_LATE
		       ? MOTION_SENSOR_ICM20608
		       : MOTION_SENSOR_MCU;
}

void board_init(const struct kbl_param *kbl_param)
{
	sysroot_init(kbl_param);

	const bool vita2k_or_later = sysroot_model_is_vita2k_or_later();

	board = (struct board){
		.i2c_speed = vita2k_or_later ? BOARD_I2C_SPEED_LATE
					     : BOARD_I2C_SPEED_EARLY,
		.motion = board_motion_sensor(),
	};
}

const struct board *board_get(void)
{
	return &board;
}
