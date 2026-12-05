#include <stddef.h>
#include "lcd.h"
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

/* Command list entries that are not commands */
#define LCD_CMD_DELAY 0x0D /* Wait size - 1 more steps */
#define LCD_CMD_END   0xFF

/*
 * 9 bit SPI words: the D/CX bit goes out first, followed by the byte MSB
 * first. The controller shifts LSB first, so the byte is bit reversed.
 */
#define LCD_SPI_DCX_DATA 1

/* Ends a backlight register list */
#define LCD_BL_END 0xFF

struct lcd_spi_cmd {
	uint8_t cmd;
	uint8_t size;
	uint8_t data[];
};

struct lcd_i2c_bl_cmd {
	uint8_t reg;
	uint8_t data;
};

static const uint8_t lcd_bl_reset_cmd_1[] = { 0x01,	  0x01,	     0x03, 0x05,
					      0x05,	  0xFF,	     0x07, 0x72,
					      LCD_BL_END, LCD_BL_END };

static const uint8_t lcd_bl_reset_cmd_2[] = { 0x01,	  0x11,	     0x03, 0x01,
					      0x05,	  0xFF,	     0x07, 0x72,
					      LCD_BL_END, LCD_BL_END };

static const uint8_t lcd_bl_reset_cmd_3[] = { 0x01,	  0x11,	     0x03, 0x01,
					      0x04,	  0x00,	     0x05, 0xFF,
					      0x06,	  0x06,	     0x07, 0x72,
					      LCD_BL_END, LCD_BL_END };

static const uint8_t lcd_bl_reset_cmd_4[] = { 0x01,	  0x11,	     0x03, 0x05,
					      0x05,	  0xFF,	     0x07, 0x72,
					      LCD_BL_END, LCD_BL_END };

static const uint8_t lcd_cmd_disp_on_1[] = { LCD_CMD_DELAY,
					     0x04,
					     MIPI_DCS_EXIT_SLEEP_MODE,
					     0x00,
					     LCD_CMD_DELAY,
					     0x0D,
					     0xB0,
					     0x01,
					     0x00,
					     0xC0,
					     0x07,
					     0x03,
					     0x21,
					     0x02,
					     0x23,
					     0x02,
					     0x07,
					     0x07,
					     0xB0,
					     0x01,
					     0x03,
					     MIPI_DCS_SET_DISPLAY_ON,
					     0x00,
					     LCD_CMD_DELAY,
					     0x01,
					     LCD_CMD_END };

static const uint8_t lcd_cmd_disp_on_2[] = { LCD_CMD_DELAY,
					     0x04,
					     MIPI_DCS_EXIT_SLEEP_MODE,
					     0x00,
					     LCD_CMD_DELAY,
					     0x0D,
					     0xB0,
					     0x01,
					     0x00,
					     0xC0,
					     0x07,
					     0x03,
					     0x1F,
					     0x02,
					     0x23,
					     0x02,
					     0x07,
					     0x07,
					     0xB0,
					     0x01,
					     0x03,
					     MIPI_DCS_SET_DISPLAY_ON,
					     0x00,
					     LCD_CMD_DELAY,
					     0x01,
					     LCD_CMD_END };

static const uint8_t lcd_cmd_disp_on_3[] = { LCD_CMD_DELAY,
					     0x04,
					     MIPI_DCS_EXIT_SLEEP_MODE,
					     0x00,
					     LCD_CMD_DELAY,
					     0x0D,
					     0xB0,
					     0x01,
					     0x00,
					     0xBB,
					     0x03,
					     0x08,
					     0xFF,
					     0x01,
					     0xB0,
					     0x01,
					     0x03,
					     LCD_CMD_DELAY,
					     0x04,
					     MIPI_DCS_SET_DISPLAY_ON,
					     0x00,
					     LCD_CMD_DELAY,
					     0x01,
					     LCD_CMD_END };

static const uint8_t lcd_cmd_disp_off[] = { MIPI_DCS_SET_DISPLAY_OFF,
					    0x00,
					    LCD_CMD_DELAY,
					    0x08,
					    MIPI_DCS_ENTER_SLEEP_MODE,
					    0x00,
					    LCD_CMD_DELAY,
					    0x06,
					    LCD_CMD_END };

static const uint8_t lcd_cmd_colormode_0[] = { 0xB0, 0x01,	 0x04, 0xC9,
					       0x01, 0x00,	 0xB0, 0x01,
					       0x03, LCD_CMD_END };

static const uint8_t lcd_cmd_colormode_1[] = { 0xB0, 0x01,	 0x04, 0xC9,
					       0x01, 0x01,	 0xB0, 0x01,
					       0x03, LCD_CMD_END };

static const uint8_t lcd_cmd_unk_0[] = { 0xB0, 0x01, 0x00, 0xB8,       0x05,
					 0x00, 0x1A, 0x18, 0x02,       0x40,
					 0xB0, 0x01, 0x03, LCD_CMD_END };

static const uint8_t lcd_cmd_unk_1[] = { 0xB0, 0x01, 0x00, 0xB8,       0x05,
					 0x01, 0x1A, 0x18, 0x02,       0x40,
					 0xB0, 0x01, 0x03, LCD_CMD_END };

static const uint8_t brightness_lut[] = { 0x1F, 0x25, 0x2B, 0x32, 0x3A, 0x43,
					  0x4D, 0x58, 0x64, 0x72, 0x81, 0x93,
					  0xA6, 0xB6, 0xCB, 0xE3, 0xFF, 0x00,
					  0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

/*
 * Append a 9 bit word to the bit buffer and push every complete 16 bit
 * half word to the TX FIFO.
 */
static inline void lcd_spi_push_word(volatile uint32_t *spi_regs,
				     uint32_t *tmpbuff, uint32_t *tmpbuff_size,
				     uint32_t word)
{
	*tmpbuff |= word << *tmpbuff_size;
	*tmpbuff_size += 9;

	while (*tmpbuff_size > 15) {
		while (spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL) ==
		       SPI_TX_FIFO_FULL)
			;

		spi_reg_write(spi_regs, SPI_REG_TX_FIFO, *tmpbuff);

		*tmpbuff >>= 16;
		*tmpbuff_size -= 16;
	}
}

static void lcd_spi_write_cmd(const struct lcd_spi_cmd *cmd)
{
	uint32_t i;
	volatile uint32_t *spi_regs = SPI_REGS(LCD_SPI_BUS);
	uint32_t tmpbuff = 0;
	uint32_t tmpbuff_size = 0;

	pervasive_clock_enable_spi(LCD_SPI_BUS);

	while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL))
		spi_reg_read(spi_regs, SPI_REG_RX_FIFO);

	spi_reg_write(spi_regs, SPI_REG_CONTROL, 0x30001);
	spi_reg_write(spi_regs, SPI_REG_START, 1);

	lcd_spi_push_word(spi_regs, &tmpbuff, &tmpbuff_size,
			  bitrev8(cmd->cmd) << 1);

	for (i = 0; i < cmd->size; i++) {
		lcd_spi_push_word(spi_regs, &tmpbuff, &tmpbuff_size,
				  (bitrev8(cmd->data[i]) << 1) |
					  LCD_SPI_DCX_DATA);
	}

	/* Pad with zero words until the bit buffer is flushed */
	while (tmpbuff_size > 0)
		lcd_spi_push_word(spi_regs, &tmpbuff, &tmpbuff_size, 0);

	spi_reg_write(spi_regs, SPI_REG_START, 1);

	while (spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL))
		;

	spi_reg_write(spi_regs, SPI_REG_START, 0);

	while (spi_reg_read(spi_regs, SPI_REG_START) & 1)
		;
	dsb();

	pervasive_clock_disable_spi(LCD_SPI_BUS);
}

static void lcd_spi_read(uint8_t *buffer, uint32_t size, int header_bits)
{
	volatile uint32_t *spi_regs = SPI_REGS(LCD_SPI_BUS);
	uint32_t readcnt = 0;
	uint32_t tmp_bits = 0;
	uint32_t tmp = 0;

	pervasive_clock_enable_spi(LCD_SPI_BUS);

	while (readcnt < size) {
		while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL) == 0)
			;

		tmp = tmp |
		      (spi_reg_read(spi_regs, SPI_REG_RX_FIFO) << tmp_bits);
		tmp_bits = tmp_bits + 16;

		if (header_bits != 0) {
			tmp_bits = tmp_bits - header_bits;
			tmp = tmp >> header_bits;
			header_bits = 0;
			if (tmp_bits == 7)
				continue;
		}

		while (tmp_bits >= 8) {
			buffer[readcnt++] = bitrev8(tmp & 0xFF);
			tmp = tmp >> 8;
			tmp_bits -= 8;
		}
	}

	pervasive_clock_disable_spi(LCD_SPI_BUS);
}

static void lcd_spi_write_cmdlist(const struct lcd_spi_cmd *cmdlist)
{
	const struct lcd_spi_cmd *cmd = cmdlist;
	int delay_count = 0;

	while (cmd) {
		if (delay_count <= 0) {
			if (cmd->cmd == LCD_CMD_END) {
				break;
			} else if (cmd->cmd == LCD_CMD_DELAY) {
				delay_count = cmd->size - 1;
				cmd++;
			} else {
				lcd_spi_write_cmd(cmd);
				cmd = (struct lcd_spi_cmd *)&cmd
					      ->data[cmd->size];
			}
		} else {
			delay_count--;
		}
		delay(16000 / 160);
	}
}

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
		lcd_spi_write_cmdlist((struct lcd_spi_cmd *)lcd_cmd_disp_off);
		return;
	} else if (brightness == 1) {
		pwm = 0x19;
	} else { /* brightness >= 2 */
		pwm = brightness_lut[((brightness - 2) * 16) / 65534];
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
	struct lcd_spi_cmd *cmdlist_on, *cmdlist_colormode, *cmdlist_unk;

	if (supplier_elective_data < 0x25) {
		cmdlist_on = (struct lcd_spi_cmd *)lcd_cmd_disp_on_2;
	} else {
		if (supplier_elective_data < 0x32)
			cmdlist_on = (struct lcd_spi_cmd *)lcd_cmd_disp_on_1;
		else
			cmdlist_on = (struct lcd_spi_cmd *)lcd_cmd_disp_on_3;
	}

	if (lcd_colormode)
		cmdlist_colormode = (struct lcd_spi_cmd *)lcd_cmd_colormode_1;
	else
		cmdlist_colormode = (struct lcd_spi_cmd *)lcd_cmd_colormode_0;

	if (lcd_unk)
		cmdlist_unk = (struct lcd_spi_cmd *)lcd_cmd_unk_1;
	else
		cmdlist_unk = (struct lcd_spi_cmd *)lcd_cmd_unk_0;

	lcd_spi_write_cmdlist(cmdlist_on);
	lcd_spi_write_cmdlist(cmdlist_colormode);
	lcd_spi_write_cmdlist(cmdlist_unk);
}

static void lcd_read_ddb(uint16_t *supplier_id,
			 uint16_t *supplier_elective_data)
{
	static const struct lcd_spi_cmd read_ddb_cmd = {
		.cmd = MIPI_DCS_READ_DDB_START,
		.size = 6,
		.data = { 0, 0, 0, 0, 0, 0 }
	};

	uint8_t ddb[12];

	lcd_spi_write_cmd(&read_ddb_cmd);
	lcd_spi_read(ddb, 6, 9);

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
