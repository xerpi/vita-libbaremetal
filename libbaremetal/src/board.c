/* SPDX-License-Identifier: MIT */
#include "board.h"
#include "syscon.h"
#include "sysroot.h"
#include "utils.h"

/* I2C speeds: models before the Vita 2000 and from it on */
#define BOARD_I2C_SPEED_EARLY 5
#define BOARD_I2C_SPEED_LATE  4

/* Memory card interface config on SoC revision 0 */
#define BOARD_MSIF_REV0_HANDHELD 0x300
#define BOARD_MSIF_REV0_DOLCE	 0
/* And on SoC revision 1, before the Vita 2000 and from it on */
#define BOARD_MSIF_REV1_EARLY	 0x35000C
#define BOARD_MSIF_REV1_LATE	 0x7000A

/* The model and the board revision under it */
#define BOARD_HARDWARE_INFO_BOARD_MASK 0xFFFF00

#define BOARD_BACKLIGHT(list) \
	((struct lcd_backlight_info){ (list), ARRAY_SIZE(list) })

/* The boards with a Conexant audio codec */
static const struct lcd_backlight_cmd board_backlight_conexant[] = {
	{ 0x01, 0x11 }, { 0x03, 0x01 }, { 0x04, 0x00 },
	{ 0x05, 0xFF }, { 0x06, 0x06 }, { 0x07, 0x72 },
};

static const struct lcd_backlight_cmd board_backlight_early[] = {
	{ 0x01, 0x11 },
	{ 0x03, 0x05 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
};

static const struct lcd_backlight_cmd board_backlight_mid[] = {
	{ 0x01, 0x11 },
	{ 0x03, 0x01 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
};

static const struct lcd_backlight_cmd board_backlight_late[] = {
	{ 0x01, 0x01 },
	{ 0x03, 0x05 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
};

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

/*
 * Compared as one number of the model and the board revision under it. Only the
 * exact revision 0x804000 is out of order.
 */
static struct lcd_backlight_info board_lcd_backlight(void)
{
	const uint32_t rev =
		sysroot_get_hardware_info() & BOARD_HARDWARE_INFO_BOARD_MASK;

	if (sysroot_is_au_codec_ic_conexant())
		return BOARD_BACKLIGHT(board_backlight_conexant);
	if (rev != 0x804000 && rev <= 0x8043FF)
		return BOARD_BACKLIGHT(board_backlight_early);
	if (rev < 0x901000)
		return BOARD_BACKLIGHT(board_backlight_mid);
	return BOARD_BACKLIGHT(board_backlight_late);
}

void board_init(const struct kbl_param *kbl_param)
{
	sysroot_init(kbl_param);

	const bool dolce = sysroot_model_is_dolce();
	const bool vita2k_or_later = sysroot_model_is_vita2k_or_later();

	board = (struct board){
		.i2c_speed = vita2k_or_later ? BOARD_I2C_SPEED_LATE
					     : BOARD_I2C_SPEED_EARLY,
		.motion = board_motion_sensor(),
		.msif = {
			.soc_rev0 = dolce ? BOARD_MSIF_REV0_DOLCE
					  : BOARD_MSIF_REV0_HANDHELD,
			.soc_rev1 = vita2k_or_later ? BOARD_MSIF_REV1_LATE
						    : BOARD_MSIF_REV1_EARLY,
		},
		.lcd_backlight = board_lcd_backlight(),
	};
}

const struct board *board_get(void)
{
	return &board;
}
