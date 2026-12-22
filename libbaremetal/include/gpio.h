/* SPDX-License-Identifier: MIT */
#ifndef GPIO_H
#define GPIO_H

enum gpio_bus {
	GPIO_BUS_0 = 0,
	GPIO_BUS_1 = 1,
};

#define GPIO_PORT_MODE_INPUT  0
#define GPIO_PORT_MODE_OUTPUT 1

#define GPIO_INT_MODE_HIGH_LEVEL_SENS 0
#define GPIO_INT_MODE_LOW_LEVEL_SENS  1
#define GPIO_INT_MODE_RISING_EDGE     2
#define GPIO_INT_MODE_FALLING_EDGE    3

/* Ports on GPIO_BUS_0 */
#define GPIO_PORT_OLED_LCD     0
#define GPIO_PORT_SYSCON_OUT   3
#define GPIO_PORT_SYSCON_IN    4
#define GPIO_PORT_GAMECARD_LED 6
#define GPIO_PORT_PS_LED       7
#define GPIO_PORT_HDMI_BRIDGE  15
#define GPIO_PORT_MOTION_OUT   27
#define GPIO_PORT_MOTION_IN    28

/* Ports on GPIO_BUS_1 */
#define GPIO1_PORT_LCD 7 /* Second LCD enable, with GPIO_PORT_OLED_LCD */

void gpio_set_port_mode(enum gpio_bus bus, int port, int mode);
int gpio_port_read(enum gpio_bus bus, int port);
void gpio_port_set(enum gpio_bus bus, int port);
void gpio_port_clear(enum gpio_bus bus, int port);
void gpio_set_intr_mode(enum gpio_bus bus, int port, int mode);
int gpio_query_intr(enum gpio_bus bus, int port);
/* Clear the interrupt of a port */
void gpio_ack_intr(enum gpio_bus bus, int port);

#endif
