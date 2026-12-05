#ifndef I2C_H
#define I2C_H

#include <stddef.h>
#include <stdint.h>

void i2c_init_bus(int bus);
void i2c_transfer_write(int bus, uint8_t addr, const void *buffer, size_t size);
void i2c_transfer_read(int bus, uint8_t addr, void *buffer, size_t size);
/* Write, then read back from the same device after a repeated start */
void i2c_transfer_write_read(int bus, uint8_t addr, const void *write_buffer,
			     size_t write_size, void *read_buffer,
			     size_t read_size);

#endif
