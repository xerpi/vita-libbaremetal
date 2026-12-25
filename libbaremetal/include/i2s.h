/* SPDX-License-Identifier: MIT */
#ifndef I2S_H
#define I2S_H

#include "dmac.h"

/*
 * The I2S ports, the registers are in i2s.c. They carry 16 bit samples at 48 kHz. Port 7 sends to the
 * audio codec of the handhelds and takes its clock from port 3.
 */
enum i2s_port {
	I2S_PORT_0,	/* Input, clock of port 3 */
	I2S_PORT_1,	/* Input, clock of port 3 */
	I2S_PORT_2,	/* Input, clock of port 5 */
	I2S_PORT_3,	/* Clock */
	I2S_PORT_4,	/* Output, clock of port 5 */
	I2S_PORT_5,	/* Clock */
	I2S_PORT_7 = 7, /* Output, clock of port 3 */
};

/* Set up a clock port, or start an input or output after its clock port */
void i2s_start(enum i2s_port port);
/* Reset the port and stop its clock */
void i2s_stop(enum i2s_port port);
/* Where the DMA controller sends the samples of an output */
struct dmac_device i2s_get_dmac_device(enum i2s_port port);

#endif
