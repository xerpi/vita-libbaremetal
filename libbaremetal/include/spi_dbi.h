/* SPDX-License-Identifier: MIT */
#ifndef SPI_DBI_H
#define SPI_DBI_H

#include <stddef.h>
#include <stdint.h>
#include "spi.h"

/*
 * MIPI DBI type C option 1 (3 line SPI) transfers: 9 bit words with the
 * D/CX bit first, clear for the command and set for its parameters.
 */

/*
 * A command list is a sequence of commands, each followed by its size and
 * parameters, with these entries that are not commands.
 */
#define SPI_DBI_CMD_DELAY 0x0D /* Wait size frames of 16 ms */
#define SPI_DBI_CMD_END	  0xFF

/* The longest reply the reads take */
#define SPI_DBI_READ_MAX 16

/* These return -1 when the panel does not answer */
[[nodiscard]] int spi_dbi_command_buf(enum spi_bus bus, uint8_t cmd,
				      const uint8_t *data, size_t size);
/* The reply in packed bytes from the bit after the command word */
[[nodiscard]] int spi_dbi_command_read(enum spi_bus bus, uint8_t cmd,
				       uint8_t *buffer, size_t size);
/*
 * The reply in 9 bit slots, one byte each after the first bit of the slot,
 * from the second slot after the command word on
 */
[[nodiscard]] int spi_dbi_command_read_slots(enum spi_bus bus, uint8_t cmd,
					     uint8_t *buffer, size_t size);
[[nodiscard]] int spi_dbi_write_cmdlist(enum spi_bus bus,
					const uint8_t *cmdlist);

/*
 * Send a command with its parameters given inline, for example
 * spi_dbi_command(bus, MIPI_DCS_SET_GAMMA_CURVE, 0). The trailing 0 in the
 * array only keeps it non empty, it is not sent.
 */
#define spi_dbi_command(bus, cmd, ...)                                       \
	spi_dbi_command_buf(                                                 \
		bus, cmd, (const uint8_t[]){ __VA_ARGS__ __VA_OPT__(, ) 0 }, \
		sizeof((const uint8_t[]){ __VA_ARGS__ __VA_OPT__(, ) 0 }) - 1)

#endif
