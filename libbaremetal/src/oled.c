#include "oled.h"
#include "oled_data.h"
#include "pervasive.h"
#include "spi_dbi.h"
#include "gpio.h"
#include "timer.h"
#include "utils.h"
#include "mipi_dcs.h"

/* After the reset line goes high, before the first command */
#define OLED_RESET_DELAY_MS 120

static bool oled_on;

/* Gamma of the level, latched by the second SET_GAMMA, then the ELVSS */
static int oled_write_gamma(uint32_t level)
{
	uint8_t cmdlist[2 + OLED_GAMMA_SIZE + 3 + 3 + 3 + 1];
	uint8_t *p = cmdlist;
	uint32_t i;

	*p++ = OLED_MCS_SET_GAMMA;
	*p++ = OLED_GAMMA_SIZE;
	for (i = 0; i < OLED_GAMMA_SIZE; i++)
		*p++ = oled_gamma[level][i];
	*p++ = OLED_MCS_SET_GAMMA;
	*p++ = 1;
	*p++ = 0;
	*p++ = MIPI_DCS_SET_GAMMA_CURVE;
	*p++ = 1;
	*p++ = 0;
	*p++ = OLED_MCS_TEMP_SWIRE;
	*p++ = 1;
	*p++ = oled_elvss[level];
	*p++ = SPI_DBI_CMD_END;

	return spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, cmdlist);
}

int oled_init(void)
{
	spi_init(SPI_BUS_OLED_LCD);
	pervasive_clock_disable_spi(SPI_BUS_OLED_LCD);

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_OLED_LCD,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_OLED_LCD);

	/* Give the panel time to come out of reset */
	mdelay(OLED_RESET_DELAY_MS);

	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_init_cmdlist);
	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_init_default_cmdlist);
	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_init_late_cmdlist);
	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD,
			      oled_color_space_mode_0_cmdlist);
	oled_write_gamma(0);
	/* Display on once the panel is set up, as Linux does */
	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_disp_on_cmdlist);
	oled_on = true;

	return 0;
}

int oled_set_brightness(uint32_t brightness)
{
	uint32_t level;
	int ret;

	if (brightness > OLED_BRIGHTNESS_MAX)
		return -1;

	if (brightness == 0) {
		oled_on = false;
		return spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD,
					     oled_disp_off_cmdlist);
	}

	level = brightness * OLED_BRIGHTNESS_LEVELS / (OLED_BRIGHTNESS_MAX + 1);
	ret = oled_write_gamma(level);
	if (ret < 0 || oled_on)
		return ret;

	oled_on = true;
	return spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_disp_on_cmdlist);
}
