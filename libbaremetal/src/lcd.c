#include <stddef.h>
#include "lcd.h"
#include "lcd_data.h"
#include "mipi_dcs.h"
#include "pervasive.h"
#include "spi.h"
#include "i2c.h"
#include "gpio.h"
#include "sysroot.h"
#include "utils.h"

#define LCD_SPI_BUS	       2
#define LCD_BACKLIGHT_I2C_BUS  1
#define LCD_BACKLIGHT_I2C_ADDR 0xC8

struct lcd_i2c_bl_cmd {
	uint8_t reg;
	uint8_t data;
};

static inline void lcd_i2c_bl_write_cmd(const struct lcd_i2c_bl_cmd *cmd)
{
	i2c_transfer_write(LCD_BACKLIGHT_I2C_BUS, LCD_BACKLIGHT_I2C_ADDR,
			   (void *)cmd, 2);
}

static void lcd_i2c_bl_write_cmdlist(const struct lcd_i2c_bl_cmd *cmdlist)
{
	while (cmdlist->reg != LCD_BL_END)
		lcd_i2c_bl_write_cmd(cmdlist++);
}

static void lcd_bl_set_brightness(uint32_t brightness)
{
	uint32_t pwm;
	struct lcd_i2c_bl_cmd cmd;

	if (brightness == 0) {
		spi_dbi_write_cmdlist(LCD_SPI_BUS, lcd_cmd_disp_off);
		return;
	} else if (brightness == 1) {
		pwm = 0x19;
	} else { /* brightness >= 2 */
		pwm = lcd_brightness_lut[((brightness - 2) * 16) / 65534];
	}

	if (pwm == 0) {
		cmd.reg = 5;
		cmd.data = pwm;
		lcd_i2c_bl_write_cmd(&cmd);
		cmd.reg = 0xE;
		cmd.data = pwm;
		lcd_i2c_bl_write_cmd(&cmd);
	} else {
		cmd.reg = 0xE;
		cmd.data = 1;
		lcd_i2c_bl_write_cmd(&cmd);
		cmd.reg = 5;
		cmd.data = pwm;
		lcd_i2c_bl_write_cmd(&cmd);
	}
}

static void lcd_bl_reset(void)
{
	struct lcd_i2c_bl_cmd *cmdlist;
	uint32_t hw_info = sysroot_get_hw_info() & 0xffff00;
	uint32_t hw_rev = hw_info - 0x804000;

	if (sysroot_is_au_codec_ic_conexant()) {
		cmdlist = (struct lcd_i2c_bl_cmd *)lcd_bl_reset_cmd_3;
	} else {
		if (hw_rev != 0)
			hw_rev = 1;

		if (hw_info > 0x8043ff)
			hw_rev = 0;

		if (hw_rev == 0) {
			if (hw_info < 0x901000)
				cmdlist = (struct lcd_i2c_bl_cmd *)
					lcd_bl_reset_cmd_2;
			else
				cmdlist = (struct lcd_i2c_bl_cmd *)
					lcd_bl_reset_cmd_1;
		} else {
			cmdlist = (struct lcd_i2c_bl_cmd *)lcd_bl_reset_cmd_4;
		}
	}

	lcd_i2c_bl_write_cmdlist(cmdlist);
}

/* Command list variants lcd_display_on() sends */
static constexpr bool lcd_colormode = false;
static constexpr bool lcd_unk = false;

static void lcd_display_on(uint16_t supplier_elective_data)
{
	const uint8_t *cmdlist_on, *cmdlist_colormode, *cmdlist_unk;

	if (supplier_elective_data < 0x25) {
		cmdlist_on = lcd_cmd_disp_on_2;
	} else {
		if (supplier_elective_data < 0x32)
			cmdlist_on = lcd_cmd_disp_on_1;
		else
			cmdlist_on = lcd_cmd_disp_on_3;
	}

	if (lcd_colormode)
		cmdlist_colormode = lcd_cmd_colormode_1;
	else
		cmdlist_colormode = lcd_cmd_colormode_0;

	if (lcd_unk)
		cmdlist_unk = lcd_cmd_unk_1;
	else
		cmdlist_unk = lcd_cmd_unk_0;

	spi_dbi_write_cmdlist(LCD_SPI_BUS, cmdlist_on);
	spi_dbi_write_cmdlist(LCD_SPI_BUS, cmdlist_colormode);
	spi_dbi_write_cmdlist(LCD_SPI_BUS, cmdlist_unk);
}

static void lcd_read_ddb(uint16_t *supplier_id,
			 uint16_t *supplier_elective_data)
{
	static const struct spi_dbi_cmd read_ddb_cmd = {
		.cmd = MIPI_DCS_READ_DDB_START,
		.size = 6,
		.data = { 0, 0, 0, 0, 0, 0 }
	};

	uint8_t ddb[12];

	spi_dbi_write(LCD_SPI_BUS, &read_ddb_cmd);
	spi_dbi_read(LCD_SPI_BUS, ddb, 6, 9);

	if (supplier_id)
		*supplier_id = ddb[0] | (ddb[1] << 8);
	if (supplier_elective_data)
		*supplier_elective_data = ddb[2] | (ddb[3] << 8);
}

int lcd_init(void)
{
	uint16_t supplier_elective_data;

	spi_init(LCD_SPI_BUS);
	pervasive_clock_disable_spi(LCD_SPI_BUS);

	gpio_set_port_mode(0, GPIO_PORT_OLED_LCD, GPIO_PORT_MODE_OUTPUT);
	gpio_set_port_mode(1, 7, GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(0, GPIO_PORT_OLED_LCD);
	gpio_port_set(1, 7);

	lcd_read_ddb(nullptr, &supplier_elective_data);

	lcd_display_on(supplier_elective_data);

	lcd_bl_reset();

	lcd_bl_set_brightness(65536 / 2);

	return 0;
}
