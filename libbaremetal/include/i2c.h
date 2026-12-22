/* SPDX-License-Identifier: MIT */
#ifndef I2C_H
#define I2C_H

#include <stddef.h>
#include <stdint.h>

enum i2c_bus {
	I2C_BUS_0 = 0,
	I2C_BUS_1 = 1,
	I2C_BUS_HDMI = I2C_BUS_1,
	I2C_BUS_LCD_BACKLIGHT = I2C_BUS_1,
};

/* Call after board_init(), the speed depends on the board */
void i2c_init_bus(enum i2c_bus bus);
/*
 * The transfers take any size but 0. They return -1 when the device does not
 * answer, on an error and if the controller stays busy.
 */
[[nodiscard]] int i2c_transfer_write(enum i2c_bus bus, uint8_t addr,
				     const void *buffer, size_t size);
[[nodiscard]] int i2c_transfer_read(enum i2c_bus bus, uint8_t addr,
				    void *buffer, size_t size);
/* Write, then read back from the same device after a repeated start */
[[nodiscard]] int i2c_transfer_write_read(enum i2c_bus bus, uint8_t addr,
					  const void *write_buffer,
					  size_t write_size, void *read_buffer,
					  size_t read_size);

#endif
