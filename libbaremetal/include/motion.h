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

/* What a calibration record is about, values of its sensor and kind */
#define MOTION_CALIBRATION_ACCEL 0
#define MOTION_CALIBRATION_GYRO	 1
#define MOTION_CALIBRATION_MAGN	 2

/* 0 to 2 is the x, y or z axis: the readings with reference on that axis */
#define MOTION_CALIBRATION_AXIS(n) (n)
#define MOTION_CALIBRATION_ZERO	   4 /* The readings of a zero */
#define MOTION_CALIBRATION_SCALE   6 /* Magnetometer, mG for one count */

/*
 * The readings of the accelerometer and the gyroscope are offset binary, so
 * 0x8000 is the zero of struct motion_sample. The reference is in g or in
 * degrees per second. The readings of the magnetometer are signed.
 */
struct motion_calibration_record {
	uint8_t sensor;
	uint8_t kind;
	float reference;
	float values[3]; /* x, y, z */
};

/* Factory values: accelerometer and gyroscope, then the magnetometer */
#define MOTION_CALIBRATION_BLOCK_INERTIAL 0
#define MOTION_CALIBRATION_BLOCK_MAGN	  1
/* A block holds at most 512 bytes */
#define MOTION_CALIBRATION_MAX_RECORDS	  25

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
/*
 * Read the records of a calibration block, a MOTION_CALIBRATION_BLOCK_XXX.
 * Call between motion_init() and motion_start(). Returns how many were
 * stored, at most max. -1 without an answer and on a sensor that does not
 * keep them itself: the ICM-20608 and microcontroller firmware from 0x2000 on.
 */
[[nodiscard]] int motion_read_calibration(
	struct motion_device *dev, uint8_t block,
	struct motion_calibration_record *records, int max);

#endif
