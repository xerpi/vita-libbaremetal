/* SPDX-License-Identifier: MIT */
#ifndef MOTION_H
#define MOTION_H

#include <stdint.h>

/* Which readings of a sample are valid */
#define MOTION_SAMPLE_ACCEL (1 << 0)
#define MOTION_SAMPLE_GYRO  (1 << 1)

/* Raw sensor readings, signed and centered on zero */
struct motion_sample {
	uint8_t flags;
	int16_t accel[3]; /* x, y, z */
	int16_t gyro[3];  /* x, y, z */
};

/*
 * Motion sensor on SPI_BUS_MOTION. Later Vita 2000 boards have a TDK
 * ICM-20608 on the bus, every other board a microcontroller that sends the
 * sensor data in framed packets. Call after syscon_init().
 */
struct motion_info {
	bool direct; /* true for the ICM-20608 */
	/* Microcontroller only, zero for the ICM-20608 */
	uint16_t firmware_version;
	uint16_t hardware_info;
};

/* The motion sensor, motion_init() fills it in */
struct motion_device {
	struct motion_info info;
	bool stopped;		/* The microcontroller is in its stop mode */
	uint32_t last_frame_us; /* timer_get_us() after its last frame */
};

int motion_init(struct motion_device *dev);
void motion_get_info(const struct motion_device *dev, struct motion_info *info);
void motion_fini(const struct motion_device *dev);
int motion_start(struct motion_device *dev);
int motion_stop(struct motion_device *dev);
/*
 * Read the samples taken since the last call, oldest first. Returns how many
 * were stored, at most max, or -1.
 */
int motion_read(struct motion_device *dev, struct motion_sample *samples,
		int max);

#endif
