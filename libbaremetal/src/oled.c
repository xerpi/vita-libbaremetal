#include "oled.h"
#include "mipi_dcs.h"
#include "pervasive.h"
#include "spi.h"
#include "gpio.h"
#include "utils.h"

#define OLED_SPI_BUS 2

/* Command list entries that are not commands */
#define OLED_CMD_DELAY 0x0D /* Wait size - 1 more steps */
#define OLED_CMD_END   0xFF

/*
 * 9 bit SPI words: the D/CX bit goes out first, followed by the byte MSB
 * first. The controller shifts LSB first, so the byte is bit reversed.
 */
#define OLED_SPI_DCX_DATA 1

struct oled_cmd {
	uint8_t cmd;
	uint8_t size;
	uint8_t data[];
};

static const uint8_t oled_init_cmdlist1[] = {
	0xF0, 2,    0x5A, 0x5A, 0xF1, 2,	   0x5A, 0x5A, 0xB0, 1,
	2,    0xF3, 1,	  0x3B, 0xF4, 4,	   0x33, 0x42, 0,    8,
	0xF5, 5,    0,	  6,	0x26, 0x35,	   3,	 0xF6, 1,    2,
	0xC6, 0xA,  0xB,  0,	0,    0x3C,	   0,	 0x22, 0,    0,
	0,    0,    0xF7, 1,	0x20, OLED_CMD_END
};

static const uint8_t oled_init_cmdlist2[] = {
	0xB2, 4,    0xB,  0xB,	0xB,  0xB,  0xB1, 3,	7,    0,    0x16,
	0xF8, 0x13, 0x7F, 0x7A, 0x89, 0x67, 0x26, 0x38, 0,    0,    9,
	0x67, 0x70, 0x88, 0x7A, 0x76, 5,    9,	  0x23, 0x23, 0x23, OLED_CMD_END
};

static const uint8_t oled_init_cmdlist3[] = {
	0xF5, 5,    0,	  6,	0x27, 0x35, 3,	  0xB2, 4,    6,
	6,    6,    6,	  0xB1, 3,    7,    0,	  0x10, 0xF8, 0x13,
	0x7F, 0x7A, 0x89, 0x67, 0x26, 0x38, 0,	  0,	9,    0x67,
	0x70, 0x88, 0x7A, 0x76, 5,    9,    0x23, 0x23, 0x23, OLED_CMD_END
};

static const uint8_t oled_disp_on_cmdlist[] = { OLED_CMD_DELAY,
						4,
						MIPI_DCS_EXIT_SLEEP_MODE,
						0,
						OLED_CMD_DELAY,
						0x0D,
						MIPI_DCS_SET_DISPLAY_ON,
						0,
						OLED_CMD_DELAY,
						1,
						OLED_CMD_END };

static const uint8_t oled_disp_off_cmdlist[] = { MIPI_DCS_SET_DISPLAY_OFF,
						 0,
						 OLED_CMD_DELAY,
						 1,
						 MIPI_DCS_ENTER_SLEEP_MODE,
						 0,
						 OLED_CMD_DELAY,
						 6,
						 OLED_CMD_END };

static const uint8_t oled_color_space_mode_0_cmdlist[] = { 0xB3, 1, 0,
							   OLED_CMD_END };

static const uint8_t oled_color_space_mode_1_cmdlist[] = { 0xB3, 1, 1,
							   OLED_CMD_END };

static const uint8_t oled_brightness_cmdlist[] = {
	0xF9, 0x16, 1,	  0x79, 0x78, 0x8D,	   0xD9,
	0xDF, 0xD5, 0xCB, 0xCF, 0xC5, 0xE5,	   0xE0,
	0xE4, 0xDC, 0xB8, 0xD4, 0xFA, 0xED,	   0xE6,
	0x2F, 0,    0x2F, 0xF9, 1,    0,	   MIPI_DCS_SET_GAMMA_CURVE,
	1,    0,    0xB2, 1,	0x15, OLED_CMD_END
};

/*
 * Append a 9 bit word to the bit buffer and push every complete 16 bit
 * half word to the TX FIFO.
 */
static inline void oled_spi_push_word(volatile uint32_t *spi_regs,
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

static void oled_write_cmd(const struct oled_cmd *cmd)
{
	uint32_t i;
	volatile uint32_t *spi_regs = SPI_REGS(OLED_SPI_BUS);
	uint32_t tmpbuff = 0;
	uint32_t tmpbuff_size = 0;

	pervasive_clock_enable_spi(OLED_SPI_BUS);

	while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL))
		spi_reg_read(spi_regs, SPI_REG_RX_FIFO);

	spi_reg_write(spi_regs, SPI_REG_CONTROL, 0x30001);
	spi_reg_write(spi_regs, SPI_REG_START, 1);

	oled_spi_push_word(spi_regs, &tmpbuff, &tmpbuff_size,
			   bitrev8(cmd->cmd) << 1);

	for (i = 0; i < cmd->size; i++) {
		oled_spi_push_word(spi_regs, &tmpbuff, &tmpbuff_size,
				   (bitrev8(cmd->data[i]) << 1) |
					   OLED_SPI_DCX_DATA);
	}

	/* Pad with zero words until the bit buffer is flushed */
	while (tmpbuff_size > 0)
		oled_spi_push_word(spi_regs, &tmpbuff, &tmpbuff_size, 0);

	while (spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL) &&
	       spi_reg_read(spi_regs, SPI_REG_TX_FIFO_LEVEL))
		;

	while (spi_reg_read(spi_regs, SPI_REG_RX_FIFO_LEVEL))
		spi_reg_read(spi_regs, SPI_REG_RX_FIFO);

	spi_reg_write(spi_regs, SPI_REG_START, 0);

	while (spi_reg_read(spi_regs, SPI_REG_START) & 1)
		;

	spi_reg_write(spi_regs, SPI_REG_CONTROL, 0x30001);
	spi_reg_read(spi_regs, SPI_REG_CONTROL);
	dsb();

	pervasive_clock_disable_spi(OLED_SPI_BUS);
}

static void oled_write_cmdlist(const struct oled_cmd *cmdlist)
{
	const struct oled_cmd *cmd = cmdlist;
	int delay_count = 0;

	while (cmd) {
		if (delay_count <= 0) {
			if (cmd->cmd == OLED_CMD_END) {
				break;
			} else if (cmd->cmd == OLED_CMD_DELAY) {
				delay_count = cmd->size - 1;
				cmd++;
			} else {
				oled_write_cmd(cmd);
				cmd = (struct oled_cmd *)&cmd->data[cmd->size];
			}
		} else {
			delay_count--;
		}
		delay(16000 / 160);
	}
}

int oled_init(void)
{
	spi_init(OLED_SPI_BUS);
	pervasive_clock_disable_spi(OLED_SPI_BUS);

	gpio_set_port_mode(0, GPIO_PORT_OLED_LCD, GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(0, GPIO_PORT_OLED_LCD);

	oled_write_cmdlist((struct oled_cmd *)oled_init_cmdlist1);
	oled_write_cmdlist((struct oled_cmd *)oled_init_cmdlist3);
	oled_write_cmdlist((struct oled_cmd *)oled_disp_on_cmdlist);
	oled_write_cmdlist((struct oled_cmd *)oled_color_space_mode_0_cmdlist);
	oled_write_cmdlist((struct oled_cmd *)oled_brightness_cmdlist);

	return 0;
}
