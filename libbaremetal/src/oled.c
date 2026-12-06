#include "oled.h"
#include "oled_data.h"
#include "pervasive.h"
#include "spi.h"
#include "gpio.h"

int oled_init(void)
{
	spi_init(SPI_BUS_OLED_LCD);
	pervasive_clock_disable_spi(SPI_BUS_OLED_LCD);

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_OLED_LCD,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_OLED_LCD);

	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_init_cmdlist);
	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_init_default_cmdlist);
	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_disp_on_cmdlist);
	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD,
			      oled_color_space_mode_0_cmdlist);
	spi_dbi_write_cmdlist(SPI_BUS_OLED_LCD, oled_brightness_min_cmdlist);

	return 0;
}
