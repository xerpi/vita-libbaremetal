/* SPDX-License-Identifier: MIT */
#ifndef MOTION_H
#define MOTION_H

#include <stdint.h>

/* Which readings of a sample are valid */
#define MOTION_SAMPLE_ACCEL (1 << 0)
#define MOTION_SAMPLE_GYRO  (1 << 1)
#define MOTION_SAMPLE_MAGN  (1 << 2)

/* What sits on SPI_BUS_MOTION */
enum motion_sensor {
	MOTION_SENSOR_MCU,	/* A microcontroller, with framed packets */
	MOTION_SENSOR_ICM20608, /* The TDK ICM-20608 itself */
};

/* Raw sensor readings, signed and centered on zero */
struct motion_sample {
	uint8_t flags;
	int16_t accel[3]; /* x, y, z */
	int16_t gyro[3];  /* x, y, z */
	int16_t magn[3];  /* x, y, z, not calibrated */
};

/*
 * Motion sensor on SPI_BUS_MOTION, the kind comes from the board. Call after
 * board_init() and syscon_init().
 */
struct motion_info {
	enum motion_sensor sensor;
	/* Microcontroller only, zero for the ICM-20608 */
	uint16_t firmware_version;
	uint16_t hardware_info;
};

/* The motion sensor, motion_init() fills it in */
struct motion_device {
	struct motion_info info;
	bool stopped;		/* The microcontroller is in its stop mode */
	bool magnetometer;	/* Ask for magnetometer readings too */
	uint32_t last_frame_us; /* timer_get_us() after its last frame */
};

/* Those that return an int return 0, or -1 when syscon or the sensor fails */
[[nodiscard]] int motion_init(struct motion_device *dev);
void motion_get_info(const struct motion_device *dev, struct motion_info *info);
int motion_fini(const struct motion_device *dev);
[[nodiscard]] int motion_start(struct motion_device *dev);
int motion_stop(struct motion_device *dev);
/*
 * Magnetometer readings on or off, from the next motion_read() on. Off after motion_init().
 * One comes with each reading of the accelerometer, 100 a second (measured on a Vita 1000).
 * Only with the microcontroller, -1 with the ICM-20608
 */
[[nodiscard]] int motion_set_magnetometer(struct motion_device *dev, bool on);
/*
 * Read the samples taken since the last call, oldest first. Returns how many
 * were stored, at most max, or -1.
 */
[[nodiscard]] int motion_read(struct motion_device *dev,
			      struct motion_sample *samples, int max);

#endif
