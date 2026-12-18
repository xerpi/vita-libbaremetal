/* SPDX-License-Identifier: MIT */
#ifndef MOTION_H
#define MOTION_H

/*
 * Motion sensor on SPI_BUS_MOTION. Later Vita 2000 boards have a TDK
 * ICM-20608 on the bus, every other board a microcontroller that sends the
 * sensor data in framed packets. Call after syscon_init().
 */
int motion_init(void);
void motion_fini(void);

#endif
