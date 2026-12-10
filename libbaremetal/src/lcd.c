#include "lcd.h"
#include "lcd_data.h"
#include "mipi_dcs.h"
#include "pervasive.h"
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
	struct lcd_bl_cmd cmd = { .reg = reg, .data = data };

	lcd_i2c_bl_write_cmd(&cmd);
}

/* The backlight setup depends on the board, told apart by the hardware info */
static void lcd_bl_reset(void)
{
	const struct lcd_bl_cmd *cmdlist;
	uint32_t hw_info = sysroot_get_hardware_info() & 0xffff00;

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

/* The DDB value lcd_init() picked the lists with, and the panel state */
static uint16_t lcd_supplier_elective_data;
static bool lcd_on;

/* Command list variants lcd_display_on() sends */
static constexpr bool lcd_colormode = false;
static constexpr bool lcd_mode = false;

static int lcd_display_on(uint16_t supplier_elective_data)
{
	const uint8_t *cmdlist_init, *cmdlist_colormode, *cmdlist_mode;

	if (supplier_elective_data < LCD_DDB_INIT_2)
		cmdlist_init = lcd_cmd_init_1;
	else if (supplier_elective_data < LCD_DDB_INIT_3)
		cmdlist_init = lcd_cmd_init_2;
	else
		cmdlist_init = lcd_cmd_init_3;

	if (lcd_colormode)
		cmdlist_colormode = lcd_cmd_colormode_1;
	else
		cmdlist_colormode = lcd_cmd_colormode_0;

	if (lcd_mode)
		cmdlist_mode = lcd_cmd_mode_1;
	else
		cmdlist_mode = lcd_cmd_mode_0;

	/* The modes go in after sleep out, before display on */
	if (spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, cmdlist_init) < 0 ||
	    spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, cmdlist_colormode) < 0 ||
	    spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, cmdlist_mode) < 0)
		return -1;

	return spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, lcd_cmd_disp_on);
}

/* DCS read_DDB: supplier ID, supplier elective data, then the 0xFF exit code */
#define LCD_DDB_EXIT_CODE 0xFF

static int lcd_read_ddb(uint16_t *supplier_id, uint16_t *supplier_elective_data)
{
	uint8_t ddb[6];

	if (spi_dbi_command_read(SPI_BUS_OLED_LCD, MIPI_DCS_READ_DDB_START, ddb,
				 sizeof(ddb)) < 0 ||
	    ddb[4] != LCD_DDB_EXIT_CODE)
		return -1;

	if (supplier_id)
		*supplier_id = ddb[0] | (ddb[1] << 8);
	if (supplier_elective_data)
		*supplier_elective_data = ddb[2] | (ddb[3] << 8);

	return 0;
}

int lcd_set_brightness(uint32_t brightness)
{
	uint32_t pwm;

	if (brightness > LCD_BRIGHTNESS_MAX)
		return -1;

	if (brightness == 0) {
		lcd_on = false;
		return spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD,
					     lcd_cmd_disp_off);
	}

	/* Display off also enters sleep, so wake the panel up first */
	if (!lcd_on) {
		if (lcd_display_on(lcd_supplier_elective_data) < 0)
			return -1;
		lcd_on = true;
	}

	if (brightness == 1)
		pwm = LCD_BL_BRIGHTNESS_MIN;
	else
		pwm = lcd_brightness_lut[((brightness - 2) * 16) / 65534];

	if (pwm == 0) {
		lcd_bl_write(LCD_BL_REG_BRIGHTNESS, 0);
		lcd_bl_write(LCD_BL_REG_ENABLE, 0);
	} else {
		lcd_bl_write(LCD_BL_REG_ENABLE, 1);
		lcd_bl_write(LCD_BL_REG_BRIGHTNESS, pwm);
	}

	return 0;
}

/*
 * True if the panel is out of sleep and showing a picture, which is how the
 * boot loader usually leaves it. Then the init lists can be skipped.
 */
static bool lcd_display_is_on(void)
{
	uint8_t mode;

	if (spi_dbi_command_read(SPI_BUS_OLED_LCD, MIPI_DCS_GET_POWER_MODE,
				 &mode, sizeof(mode)) < 0)
		return false;

	mode &= ~MIPI_DCS_POWER_MODE_RESERVED_MASK;

	return mode ==
	       (MIPI_DCS_POWER_MODE_DISPLAY | MIPI_DCS_POWER_MODE_NORMAL_MODE |
		MIPI_DCS_POWER_MODE_SLEEP_OUT);
}

int lcd_init(void)
{
	uint16_t supplier_elective_data;
	bool already_on;
	int ret;

	spi_init(SPI_BUS_OLED_LCD);
	pervasive_clock_disable_spi(SPI_BUS_OLED_LCD);

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_OLED_LCD,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_set_port_mode(GPIO_BUS_1, GPIO1_PORT_LCD, GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_OLED_LCD);
	gpio_port_set(GPIO_BUS_1, GPIO1_PORT_LCD);

	already_on = lcd_display_is_on();

	/* Give the panel time to come out of reset */
	if (!already_on)
		mdelay(LCD_RESET_DELAY_MS);

	/* Without a valid DDB, use the lists of the newest panels */
	if (lcd_read_ddb(nullptr, &supplier_elective_data) < 0 ||
	    supplier_elective_data == 0)
		supplier_elective_data = LCD_DDB_INIT_3;
	lcd_supplier_elective_data = supplier_elective_data;

	if (!already_on) {
		ret = lcd_display_on(supplier_elective_data);
		if (ret < 0)
			return ret;
	}
	lcd_on = true;

	lcd_bl_reset();

	return lcd_set_brightness(LCD_BRIGHTNESS_MAX / 2);
}
