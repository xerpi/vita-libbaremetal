#include "oled.h"
#include "oled_data.h"
#include "pervasive.h"
#include "spi.h"
#include "gpio.h"
#include "utils.h"

#define OLED_SPI_BUS 2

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
