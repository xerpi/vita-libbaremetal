#ifndef SPI_DBI_H
#define SPI_DBI_H

#include <stdint.h>
#include "spi.h"

/*
 * MIPI DBI type C option 1 (3 line SPI) transfers: 9 bit words with the
 * D/CX bit first, clear for the command and set for its parameters.
 */
struct spi_dbi_cmd {
	uint8_t cmd;
	uint8_t size;
	uint8_t data[];
};

/*
 * A command list is a sequence of commands, each followed by its size and
 * parameters, with these entries that are not commands.
 */
#define SPI_DBI_CMD_DELAY 0x0D /* Wait size frames of 16 ms */
#define SPI_DBI_CMD_END	  0xFF

/* These return -1 when the panel does not answer */
int spi_dbi_write(enum spi_bus bus, const struct spi_dbi_cmd *cmd);
int spi_dbi_read(enum spi_bus bus, uint8_t *buffer, uint32_t size,
		 uint32_t dummy_bits);
int spi_dbi_write_cmdlist(enum spi_bus bus, const uint8_t *cmdlist);

#endif
