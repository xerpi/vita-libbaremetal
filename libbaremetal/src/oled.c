#include "oled.h"
#include "oled_data.h"
#include "pervasive.h"
#include "spi.h"
#include "gpio.h"
#include "utils.h"

#define OLED_SPI_BUS 2

int oled_init(void)
{
	spi_init(OLED_SPI_BUS);
	pervasive_clock_disable_spi(OLED_SPI_BUS);

	gpio_set_port_mode(0, GPIO_PORT_OLED_LCD, GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(0, GPIO_PORT_OLED_LCD);

	spi_dbi_write_cmdlist(OLED_SPI_BUS, oled_init_cmdlist1);
	spi_dbi_write_cmdlist(OLED_SPI_BUS, oled_init_cmdlist3);
	spi_dbi_write_cmdlist(OLED_SPI_BUS, oled_disp_on_cmdlist);
	spi_dbi_write_cmdlist(OLED_SPI_BUS, oled_color_space_mode_0_cmdlist);
	spi_dbi_write_cmdlist(OLED_SPI_BUS, oled_brightness_cmdlist);

	return 0;
}
