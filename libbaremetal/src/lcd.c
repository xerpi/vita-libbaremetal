/* SPDX-License-Identifier: MIT */
#include "lcd.h"
#include "mipi_dcs.h"
#include "spi_dbi.h"
#include "i2c.h"
#include "gpio.h"
#include "sysroot.h"
#include "timer.h"
#include "utils.h"

#define LCD_BACKLIGHT_I2C_ADDR 0xC8

#define LCD_BL_REG_BRIGHTNESS 0x05
#define LCD_BL_REG_ENABLE     0x0E

/* First DDB supplier elective data of lcd_cmd_init_2 and _3 */
#define LCD_DDB_INIT_2 0x25
#define LCD_DDB_INIT_3 0x32

/* After the reset lines go high, before the first command */
#define LCD_RESET_DELAY_MS 120

/* Brightness 1, the dimmest level */
#define LCD_BL_BRIGHTNESS_MIN 0x19

/* The backlight goes up at most this much PWM duty a frame */
#define LCD_BL_RAMP_STEP 64
#define LCD_BL_RAMP_US	 16000

/* Ends a backlight register list */
#define LCD_BL_END 0xFF

/*
 * Manufacturer command access: 0 unlocks the manufacturer commands and 3
 * locks them again, as Linux drivers/gpu/drm/panel/panel-jdi-lt070me05000.c
 * does
 */
#define LCD_MCS_ACCESS	      0xB0
#define LCD_MCS_ACCESS_UNLOCK 0x00
#define LCD_MCS_ACCESS_LOCK   0x03

/* DCS read_DDB: supplier ID, supplier elective data, then the 0xFF exit code */
#define LCD_DDB_EXIT_CODE 0xFF

/* Backlight controller register write */
struct lcd_bl_cmd {
	uint8_t reg;
	uint8_t data;
};

/* clang-format off */
/* Backlight setup for the boards lcd_bl_reset() tells apart */
static const struct lcd_bl_cmd lcd_bl_reset_cmd_early[] = {
	{ 0x01, 0x11 },
	{ 0x03, 0x05 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
	{ LCD_BL_END, LCD_BL_END },
};

static const struct lcd_bl_cmd lcd_bl_reset_cmd_mid[] = {
	{ 0x01, 0x11 },
	{ 0x03, 0x01 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
	{ LCD_BL_END, LCD_BL_END },
};

static const struct lcd_bl_cmd lcd_bl_reset_cmd_late[] = {
	{ 0x01, 0x01 },
	{ 0x03, 0x05 },
	{ 0x05, 0xFF },
	{ 0x07, 0x72 },
	{ LCD_BL_END, LCD_BL_END },
};

static const struct lcd_bl_cmd lcd_bl_reset_cmd_conexant[] = {
	{ 0x01, 0x11 },
	{ 0x03, 0x01 },
	{ 0x04, 0x00 },
	{ 0x05, 0xFF },
	{ 0x06, 0x06 },
	{ 0x07, 0x72 },
	{ LCD_BL_END, LCD_BL_END },
};

/*
 * Sleep out and panel setup for the DDB supplier elective data ranges, see
 * lcd_display_on(), then lcd_cmd_disp_on once the modes are set
 */
static const uint8_t lcd_cmd_init_1[] = {
	SPI_DBI_CMD_DELAY, 0x04,
	MIPI_DCS_EXIT_SLEEP_MODE, 0x00,
	SPI_DBI_CMD_DELAY, 0x0D,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xC0, 0x07, 0x03, 0x1F, 0x02, 0x23, 0x02, 0x07, 0x07,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END,
};

static const uint8_t lcd_cmd_init_2[] = {
	SPI_DBI_CMD_DELAY, 0x04,
	MIPI_DCS_EXIT_SLEEP_MODE, 0x00,
	SPI_DBI_CMD_DELAY, 0x0D,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xC0, 0x07, 0x03, 0x21, 0x02, 0x23, 0x02, 0x07, 0x07,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END,
};

static const uint8_t lcd_cmd_init_3[] = {
	SPI_DBI_CMD_DELAY, 0x04,
	MIPI_DCS_EXIT_SLEEP_MODE, 0x00,
	SPI_DBI_CMD_DELAY, 0x0D,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xBB, 0x03, 0x08, 0xFF, 0x01,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_DELAY, 0x04,
	SPI_DBI_CMD_END,
};

static const uint8_t lcd_cmd_disp_on[] = {
	MIPI_DCS_SET_DISPLAY_ON, 0x00,
	SPI_DBI_CMD_DELAY, 0x01,
	SPI_DBI_CMD_END,
};

static const uint8_t lcd_cmd_disp_off[] = {
	MIPI_DCS_SET_DISPLAY_OFF, 0x00,
	SPI_DBI_CMD_DELAY, 0x08,
	MIPI_DCS_ENTER_SLEEP_MODE, 0x00,
	SPI_DBI_CMD_DELAY, 0x06,
	SPI_DBI_CMD_END,
};

static const uint8_t lcd_cmd_colormode_0[] = {
	LCD_MCS_ACCESS, 0x01, 0x04,
	0xC9, 0x01, 0x00,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END,
};

static const uint8_t lcd_cmd_colormode_1[] = {
	LCD_MCS_ACCESS, 0x01, 0x04,
	0xC9, 0x01, 0x01,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END,
};

/* Panel mode, written through command 0xB8 */
static const uint8_t lcd_cmd_mode_0[] = {
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xB8, 0x05, 0x00, 0x1A, 0x18, 0x02, 0x40,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END,
};

static const uint8_t lcd_cmd_mode_1[] = {
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_UNLOCK,
	0xB8, 0x05, 0x01, 0x1A, 0x18, 0x02, 0x40,
	LCD_MCS_ACCESS, 0x01, LCD_MCS_ACCESS_LOCK,
	SPI_DBI_CMD_END,
};

static const uint8_t lcd_brightness_lut[] = {
	0x1F, 0x25, 0x2B, 0x32,
	0x3A, 0x43, 0x4D, 0x58,
	0x64, 0x72, 0x81, 0x93,
	0xA6, 0xB6, 0xCB, 0xE3,
	0xFF,
};
/* clang-format on */

static inline void lcd_i2c_bl_write_cmd(const struct lcd_bl_cmd *cmd)
{
	i2c_transfer_write(I2C_BUS_LCD_BACKLIGHT, LCD_BACKLIGHT_I2C_ADDR, cmd,
			   sizeof(*cmd));
}

static void lcd_i2c_bl_write_cmdlist(const struct lcd_bl_cmd *cmdlist)
{
	while (cmdlist->reg != LCD_BL_END)
		lcd_i2c_bl_write_cmd(cmdlist++);
}

static void lcd_bl_write(uint8_t reg, uint8_t data)
{
	const struct lcd_bl_cmd cmd = { .reg = reg, .data = data };

	lcd_i2c_bl_write_cmd(&cmd);
}

/* The backlight setup depends on the board, told apart by the hardware info */
static void lcd_bl_reset(void)
{
	const struct lcd_bl_cmd *cmdlist;
	const uint32_t hw_info = sysroot_get_hardware_info() & 0xffff00;

	if (sysroot_is_au_codec_ic_conexant())
		cmdlist = lcd_bl_reset_cmd_conexant;
	else if (hw_info != 0x804000 && hw_info <= 0x8043ff)
		cmdlist = lcd_bl_reset_cmd_early;
	else if (hw_info < 0x901000)
		cmdlist = lcd_bl_reset_cmd_mid;
	else
		cmdlist = lcd_bl_reset_cmd_late;

	lcd_i2c_bl_write_cmdlist(cmdlist);
}

static const uint8_t *lcd_color_mode_cmdlist(uint8_t mode)
{
	return mode == LCD_COLOR_MODE_1 ? lcd_cmd_colormode_1
					: lcd_cmd_colormode_0;
}

static const uint8_t *lcd_panel_mode_cmdlist(uint8_t mode)
{
	return mode == LCD_PANEL_MODE_1 ? lcd_cmd_mode_1 : lcd_cmd_mode_0;
}

static int lcd_display_on(const struct lcd *lcd)
{
	const uint16_t supplier_elective_data = lcd->supplier_elective_data;
	const uint8_t *cmdlist_init, *cmdlist_colormode, *cmdlist_mode;

	if (supplier_elective_data < LCD_DDB_INIT_2)
		cmdlist_init = lcd_cmd_init_1;
	else if (supplier_elective_data < LCD_DDB_INIT_3)
		cmdlist_init = lcd_cmd_init_2;
	else
		cmdlist_init = lcd_cmd_init_3;

	cmdlist_colormode = lcd_color_mode_cmdlist(lcd->color_mode);
	cmdlist_mode = lcd_panel_mode_cmdlist(lcd->panel_mode);

	/* The modes go in after sleep out, before display on */
	if (spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, cmdlist_init) < 0 ||
	    spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, cmdlist_colormode) < 0 ||
	    spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, cmdlist_mode) < 0) {
		return -1;
	}

	return spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, lcd_cmd_disp_on);
}

static int lcd_read_ddb(uint16_t *supplier_id, uint16_t *supplier_elective_data)
{
	uint8_t ddb[6];

	if (spi_dbi_command_read(SPI_BUS_OLED_LCD, MIPI_DCS_READ_DDB_START, ddb,
				 sizeof(ddb)) < 0 ||
	    ddb[4] != LCD_DDB_EXIT_CODE) {
		return -1;
	}

	*supplier_id = ddb[0] | (ddb[1] << 8);
	*supplier_elective_data = ddb[2] | (ddb[3] << 8);

	return 0;
}

/*
 * True if the panel is out of sleep and showing a picture, which is how the
 * boot loader usually leaves it. Then the init lists can be skipped.
 */
static bool lcd_left_on(void)
{
	uint8_t mode;

	if (spi_dbi_command_read(SPI_BUS_OLED_LCD, MIPI_DCS_GET_POWER_MODE,
				 &mode, sizeof(mode)) < 0) {
		return false;
	}

	mode &= ~MIPI_DCS_POWER_MODE_RESERVED_MASK;

	return mode ==
	       (MIPI_DCS_POWER_MODE_DISPLAY | MIPI_DCS_POWER_MODE_NORMAL_MODE |
		MIPI_DCS_POWER_MODE_SLEEP_OUT);
}

/*
 * Set the backlight PWM duty, 0 turns the backlight off. It goes up a step a
 * frame and down at once.
 */
static void lcd_bl_set(struct lcd *lcd, uint8_t pwm)
{
	uint32_t duty = lcd->backlight;

	if (pwm == 0) {
		lcd_bl_write(LCD_BL_REG_BRIGHTNESS, 0);
		if (lcd->backlight != 0)
			lcd_bl_write(LCD_BL_REG_ENABLE, 0);
	} else {
		if (lcd->backlight == 0)
			lcd_bl_write(LCD_BL_REG_ENABLE, 1);
		while (duty + LCD_BL_RAMP_STEP < pwm) {
			duty += LCD_BL_RAMP_STEP;
			lcd_bl_write(LCD_BL_REG_BRIGHTNESS, duty);
			udelay(LCD_BL_RAMP_US);
		}
		lcd_bl_write(LCD_BL_REG_BRIGHTNESS, pwm);
	}

	lcd->backlight = pwm;
}

int lcd_set_brightness(struct lcd *lcd, uint32_t brightness)
{
	uint8_t pwm;

	if (brightness > LCD_BRIGHTNESS_MAX)
		return -1;

	if (brightness == 0) {
		if (lcd->on) {
			if (spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD,
						  lcd_cmd_disp_off) < 0) {
				return -1;
			}
			lcd->on = false;
		}
		lcd_bl_set(lcd, 0);
		return 0;
	}

	/* Display off also enters sleep, so wake the panel up first */
	if (!lcd->on) {
		if (lcd_display_on(lcd) < 0)
			return -1;
		lcd->on = true;
	}

	if (brightness == 1)
		pwm = LCD_BL_BRIGHTNESS_MIN;
	else
		pwm = lcd_brightness_lut[((brightness - 2) * 16) / 65534];

	lcd_bl_set(lcd, pwm);
	return 0;
}

int lcd_init(struct lcd *lcd)
{
	uint16_t supplier_elective_data;
	bool already_on;
	int ret;

	*lcd = (struct lcd){};

	spi_init_dbi(SPI_BUS_OLED_LCD, SPI_CLOCK_DIV_LCD);

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_OLED_LCD,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_set_port_mode(GPIO_BUS_1, GPIO1_PORT_LCD, GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_OLED_LCD);
	gpio_port_set(GPIO_BUS_1, GPIO1_PORT_LCD);

	already_on = lcd_left_on();

	/* Give the panel time to come out of reset */
	if (!already_on)
		mdelay(LCD_RESET_DELAY_MS);

	/* Without a valid DDB, use the lists of the newest panels */
	if (lcd_read_ddb(&lcd->supplier_id, &supplier_elective_data) < 0 ||
	    supplier_elective_data == 0) {
		supplier_elective_data = LCD_DDB_INIT_3;
	}
	lcd->supplier_elective_data = supplier_elective_data;

	if (!already_on) {
		ret = lcd_display_on(lcd);
		if (ret < 0)
			return ret;
	}
	lcd->on = true;

	lcd_bl_reset();

	return lcd_set_brightness(lcd, LCD_BRIGHTNESS_INIT);
}

int lcd_set_color_mode(struct lcd *lcd, uint8_t mode)
{
	if (mode > LCD_COLOR_MODE_1)
		return -1;

	if (lcd->on &&
	    spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD,
				  lcd_color_mode_cmdlist(mode)) < 0) {
		return -1;
	}

	lcd->color_mode = mode;
	return 0;
}

int lcd_set_panel_mode(struct lcd *lcd, uint8_t mode)
{
	if (mode > LCD_PANEL_MODE_1)
		return -1;

	if (lcd->on &&
	    spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD,
				  lcd_panel_mode_cmdlist(mode)) < 0) {
		return -1;
	}

	lcd->panel_mode = mode;
	return 0;
}

int lcd_display_is_on(const struct lcd *lcd)
{
	uint8_t mode;

	if (spi_dbi_command_read(SPI_BUS_OLED_LCD, MIPI_DCS_GET_POWER_MODE,
				 &mode, sizeof(mode)) < 0) {
		return -1;
	}

	return !!(mode & MIPI_DCS_POWER_MODE_DISPLAY);
}
