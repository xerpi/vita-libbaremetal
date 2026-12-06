#include "lcd_data.h"
#include "spi.h"
#include "mipi_dcs.h"

/*
 * Manufacturer command access: 0 unlocks the manufacturer commands and 3
 * locks them again, as Linux drivers/gpu/drm/panel/panel-jdi-lt070me05000.c
 * does
 */
#define LCD_MCS_ACCESS	      0xB0
#define LCD_MCS_ACCESS_UNLOCK 0x00
#define LCD_MCS_ACCESS_LOCK   0x03

/* clang-format off */
const struct lcd_bl_cmd lcd_bl_reset_cmd_early[] = {
	{ 0x01, 0x11 },
	{ 0x03, 0x05 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
	{ LCD_BL_END, LCD_BL_END },
};

const struct lcd_bl_cmd lcd_bl_reset_cmd_mid[] = {
	{ 0x01, 0x11 },
	{ 0x03, 0x01 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
	{ LCD_BL_END, LCD_BL_END },
};

const struct lcd_bl_cmd lcd_bl_reset_cmd_late[] = {
	{ 0x01, 0x01 },
	{ 0x03, 0x05 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
	{ LCD_BL_END, LCD_BL_END },
};

const struct lcd_bl_cmd lcd_bl_reset_cmd_conexant[] = {
	{ 0x01, 0x11 },
	{ 0x03, 0x01 },
	{ 0x04, 0x00 },
	{ 0x05, 0xFF },
	{ 0x06, 0x06 },
	{ 0x07, 0x72 },
	{ LCD_BL_END, LCD_BL_END },
};

const uint8_t lcd_cmd_disp_on_1[] = {
	SPI_DBI_CMD_DELAY, 0x04,
	MIPI_DCS_EXIT_SLEEP_MODE, 0x00,
	SPI_DBI_CMD_DELAY, 0x0D,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xC0, 0x07, 0x03, 0x1F, 0x02, 0x23, 0x02, 0x07, 0x07,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	MIPI_DCS_SET_DISPLAY_ON, 0x00,
	SPI_DBI_CMD_DELAY, 0x01,
	SPI_DBI_CMD_END
};

const uint8_t lcd_cmd_disp_on_2[] = {
	SPI_DBI_CMD_DELAY, 0x04,
	MIPI_DCS_EXIT_SLEEP_MODE, 0x00,
	SPI_DBI_CMD_DELAY, 0x0D,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xC0, 0x07, 0x03, 0x21, 0x02, 0x23, 0x02, 0x07, 0x07,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	MIPI_DCS_SET_DISPLAY_ON, 0x00,
	SPI_DBI_CMD_DELAY, 0x01,
	SPI_DBI_CMD_END
};

const uint8_t lcd_cmd_disp_on_3[] = {
	SPI_DBI_CMD_DELAY, 0x04,
	MIPI_DCS_EXIT_SLEEP_MODE, 0x00,
	SPI_DBI_CMD_DELAY, 0x0D,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xBB, 0x03, 0x08, 0xFF, 0x01,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_DELAY, 0x04,
	MIPI_DCS_SET_DISPLAY_ON, 0x00,
	SPI_DBI_CMD_DELAY, 0x01,
	SPI_DBI_CMD_END
};

const uint8_t lcd_cmd_disp_off[] = {
	MIPI_DCS_SET_DISPLAY_OFF, 0x00,
	SPI_DBI_CMD_DELAY, 0x08,
	MIPI_DCS_ENTER_SLEEP_MODE, 0x00,
	SPI_DBI_CMD_DELAY, 0x06,
	SPI_DBI_CMD_END
};

const uint8_t lcd_cmd_colormode_0[] = {
	LCD_MCS_ACCESS, 0x01, 0x04,
	0xC9, 0x01, 0x00,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END
};

const uint8_t lcd_cmd_colormode_1[] = {
	LCD_MCS_ACCESS, 0x01, 0x04,
	0xC9, 0x01, 0x01,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END
};

const uint8_t lcd_cmd_mode_0[] = {
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xB8, 0x05, 0x00, 0x1A, 0x18, 0x02, 0x40,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END
};

const uint8_t lcd_cmd_mode_1[] = {
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xB8, 0x05, 0x01, 0x1A, 0x18, 0x02, 0x40,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END
};

const uint8_t lcd_brightness_lut[] = {
	0x1F, 0x25, 0x2B, 0x32,
	0x3A, 0x43, 0x4D, 0x58,
	0x64, 0x72, 0x81, 0x93,
	0xA6, 0xB6, 0xCB, 0xE3,
	0xFF,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
/* clang-format on */
