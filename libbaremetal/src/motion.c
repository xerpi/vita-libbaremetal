/* SPDX-License-Identifier: MIT */
#include "motion.h"
#include "gpio.h"
#include "spi.h"
#include "syscon.h"
#include "timer.h"

/* Bus clock divider for the microcontroller */
#define MOTION_MCU_CLOCK_DIV 6

/* Reset pulse of the microcontroller, then the time it takes to start */
#define MOTION_MCU_RESET_MS 2
#define MOTION_MCU_START_MS 80

/* True when the ICM-20608 sits on the bus, false for the microcontroller */
static bool g_direct;

static void motion_mcu_reset(void)
{
	syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 0);
	mdelay(MOTION_MCU_RESET_MS);
	syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 1);
	mdelay(MOTION_MCU_START_MS);
}

static int motion_mcu_init(void)
{
	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_MOTION_OUT,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_MOTION_IN,
			   GPIO_PORT_MODE_INPUT);

	spi_init_bytes(SPI_BUS_MOTION, MOTION_MCU_CLOCK_DIV);

	gpio_port_set(GPIO_BUS_0, GPIO_PORT_MOTION_OUT);
	motion_mcu_reset();

	return 0;
}

int motion_init(void)
{
	g_direct = (syscon_get_hardware_info() &
		    SYSCON_HARDWARE_INFO_MODEL_MASK) ==
		   SYSCON_HARDWARE_INFO_MODEL_VITA2K_LATE;

	if (syscon_motion_set_power(true) < 0)
		return -1;

	if (g_direct)
		return 0;

	return motion_mcu_init();
}

void motion_fini(void)
{
	if (!g_direct) {
		syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 0);
		gpio_port_clear(GPIO_BUS_0, GPIO_PORT_MOTION_OUT);
	}

	syscon_motion_set_power(false);
}
