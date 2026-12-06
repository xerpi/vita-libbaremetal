#include "oled_data.h"
#include "spi.h"
#include "mipi_dcs.h"

/*
 * Manufacturer commands of the Samsung AMS495QA01 panel, named as in Linux
 * drivers/gpu/drm/panel/panel-magnachip-d53e6ea8966.c. That driver leaves
 * 0xB0, 0xB3, 0xB4, 0xB5, 0xC6, 0xF3 and 0xF6 undocumented.
 */
#define OLED_MCS_ELVSS_ON	     0xB1
#define OLED_MCS_TEMP_SWIRE	     0xB2
#define OLED_MCS_PASSWORD_0	     0xF0
#define OLED_MCS_PASSWORD_1	     0xF1
#define OLED_MCS_ANALOG_PWR_CTL_0    0xF4
#define OLED_MCS_ANALOG_PWR_CTL_1    0xF5
#define OLED_MCS_GTCON_SET	     0xF7
#define OLED_MCS_GATELESS_SIGNAL_SET 0xF8
#define OLED_MCS_SET_GAMMA	     0xF9

/* Linux sends 0 here, the color space modes below use 0 and 1 */
#define OLED_MCS_COLOR_SPACE_MODE 0xB3

/* clang-format off */
const uint8_t oled_init_cmdlist[] = {
	OLED_MCS_PASSWORD_0, 2, 0x5A, 0x5A,
	OLED_MCS_PASSWORD_1, 2, 0x5A, 0x5A,
	0xB0, 1, 2,
	0xF3, 1, 0x3B,
	OLED_MCS_ANALOG_PWR_CTL_0, 4, 0x33, 0x42, 0, 8,
	OLED_MCS_ANALOG_PWR_CTL_1, 5, 0, 6, 0x26, 0x35, 3,
	0xF6, 1, 2,
	0xC6, 0xA, 0xB, 0, 0, 0x3C, 0, 0x22, 0, 0, 0, 0,
	OLED_MCS_GTCON_SET, 1, 0x20,
	SPI_DBI_CMD_END
};

const uint8_t oled_init_rev4_cmdlist[] = {
	OLED_MCS_TEMP_SWIRE, 4, 0xB, 0xB, 0xB, 0xB,
	OLED_MCS_ELVSS_ON, 3, 7, 0, 0x16,
	OLED_MCS_GATELESS_SIGNAL_SET, 0x13, 0x7F, 0x7A, 0x89, 0x67, 0x26, 0x38, 0, 0, 9, 0x67, 0x70, 0x88, 0x7A, 0x76, 5, 9, 0x23, 0x23, 0x23,
	SPI_DBI_CMD_END
};

const uint8_t oled_init_default_cmdlist[] = {
	OLED_MCS_ANALOG_PWR_CTL_1, 5, 0, 6, 0x27, 0x35, 3,
	OLED_MCS_TEMP_SWIRE, 4, 6, 6, 6, 6,
	OLED_MCS_ELVSS_ON, 3, 7, 0, 0x10,
	OLED_MCS_GATELESS_SIGNAL_SET, 0x13, 0x7F, 0x7A, 0x89, 0x67, 0x26, 0x38, 0, 0, 9, 0x67, 0x70, 0x88, 0x7A, 0x76, 5, 9, 0x23, 0x23, 0x23,
	SPI_DBI_CMD_END
};

const uint8_t oled_init_late_cmdlist[] = {
	0xB5, 0x15, 0xFF, 0xEF, 0x35, 0x42, 0x0D, 0xD7, 0xFF, 0x07, 0xFF, 0xFF, 0xFD, 0, 1, 0xFF, 5, 0x12, 0x0F, 0xFF, 0xFF, 0xFF, 0xFF,
	0xB4, 1, 0x15,
	SPI_DBI_CMD_END
};

const uint8_t oled_disp_on_cmdlist[] = {
	SPI_DBI_CMD_DELAY, 4,
	MIPI_DCS_EXIT_SLEEP_MODE, 0,
	SPI_DBI_CMD_DELAY, 0x0D,
	MIPI_DCS_SET_DISPLAY_ON, 0,
	SPI_DBI_CMD_DELAY, 1,
	SPI_DBI_CMD_END
};

const uint8_t oled_disp_off_cmdlist[] = {
	MIPI_DCS_SET_DISPLAY_OFF, 0,
	SPI_DBI_CMD_DELAY, 1,
	MIPI_DCS_ENTER_SLEEP_MODE, 0,
	SPI_DBI_CMD_DELAY, 6,
	SPI_DBI_CMD_END
};

const uint8_t oled_color_space_mode_0_cmdlist[] = {
	OLED_MCS_COLOR_SPACE_MODE, 1, 0,
	SPI_DBI_CMD_END
};

const uint8_t oled_color_space_mode_1_cmdlist[] = {
	OLED_MCS_COLOR_SPACE_MODE, 1, 1,
	SPI_DBI_CMD_END
};

const uint8_t oled_brightness_min_cmdlist[] = {
	OLED_MCS_SET_GAMMA, 0x16, 1, 0x79, 0x78, 0x8D, 0xD9, 0xDF, 0xD5, 0xCB, 0xCF, 0xC5, 0xE5, 0xE0, 0xE4, 0xDC, 0xB8, 0xD4, 0xFA, 0xED, 0xE6, 0x2F, 0, 0x2F,
	OLED_MCS_SET_GAMMA, 1, 0,
	MIPI_DCS_SET_GAMMA_CURVE, 1, 0,
	OLED_MCS_TEMP_SWIRE, 1, 0x15,
	SPI_DBI_CMD_END
};
/* clang-format on */
