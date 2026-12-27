/* SPDX-License-Identifier: MIT */
#include "motion.h"
#include "board.h"
#include "gpio.h"
#include "libc.h"
#include "spi.h"
#include "syscon.h"
#include "timer.h"
#include "utils.h"

/* TDK ICM-20608 registers, from its datasheet */
#define ICM20608_REG_SMPLRT_DIV	   0x19
#define ICM20608_REG_CONFIG	   0x1A
#define ICM20608_REG_GYRO_CONFIG   0x1B
#define ICM20608_REG_ACCEL_CONFIG  0x1C
#define ICM20608_REG_ACCEL_CONFIG2 0x1D
#define ICM20608_REG_FIFO_EN	   0x23
#define ICM20608_REG_INT_PIN_CFG   0x37
#define ICM20608_REG_INT_ENABLE	   0x38
#define ICM20608_REG_USER_CTRL	   0x6A
#define ICM20608_REG_PWR_MGMT_1	   0x6B
#define ICM20608_REG_PWR_MGMT_2	   0x6C
#define ICM20608_REG_FIFO_COUNTH   0x72
#define ICM20608_REG_FIFO_R_W	   0x74
#define ICM20608_REG_WHO_AM_I	   0x75

/* Set in the register address byte to read */
#define ICM20608_READ BIT(7)

#define ICM20608_WHO_AM_I_VALUE 0xAF

#define ICM20608_PWR_MGMT_1_DEVICE_RESET BIT(7)
#define ICM20608_PWR_MGMT_1_SLEEP	 BIT(6)
#define ICM20608_PWR_MGMT_1_CLKSEL_AUTO	 1

#define ICM20608_USER_CTRL_FIFO_EN	BIT(6)
#define ICM20608_USER_CTRL_I2C_IF_DIS	BIT(4)
#define ICM20608_USER_CTRL_FIFO_RST	BIT(2)
#define ICM20608_USER_CTRL_SIG_COND_RST BIT(0)
/* The reset bits clear themselves */
#define ICM20608_USER_CTRL_RESETS \
	(ICM20608_USER_CTRL_FIFO_RST | ICM20608_USER_CTRL_SIG_COND_RST)
/* FIFO on, SPI only, and both reset */
#define ICM20608_USER_CTRL_RUN                                        \
	(ICM20608_USER_CTRL_FIFO_EN | ICM20608_USER_CTRL_I2C_IF_DIS | \
	 ICM20608_USER_CTRL_RESETS)

#define ICM20608_FIFO_EN_GYRO  (BIT(6) | BIT(5) | BIT(4))
#define ICM20608_FIFO_EN_ACCEL BIT(3)

/* 1 kHz internal rate divided by 1 + 1, a sample every 2 ms */
#define ICM20608_SMPLRT_DIV_500HZ 1
#define ICM20608_DLPF_CFG_3	  3
#define ICM20608_GYRO_FS_2000DPS  (3 << 3)
#define ICM20608_ACCEL_FS_4G	  (1 << 3)
#define ICM20608_A_DLPF_CFG_3	  3

#define ICM20608_FIFO_COUNT_MASK  0x1FFF
#define ICM20608_FIFO_SIZE	  512
/* Accelerometer then gyroscope, big endian 16 bit words */
#define ICM20608_FIFO_SAMPLE_SIZE 12
#define ICM20608_FIFO_MAX_SAMPLES \
	((SPI_TRANSFER_MAX_SIZE - 1) / ICM20608_FIFO_SAMPLE_SIZE)

/* Bus clock divider for the ICM-20608 */
#define ICM20608_CLOCK_DIV 3 /* 6 MHz */

#define ICM20608_POWER_UP_MS 100
#define ICM20608_RESET_MS    100
#define ICM20608_WAKE_MS     5
#define ICM20608_START_MS    100
#define ICM20608_INIT_TRIES  2

/* Bus clock divider for the microcontroller */
#define MOTION_MCU_CLOCK_DIV 6 /* 750 kHz */

/* Reset pulse of the microcontroller, then the time it takes to start */
#define MOTION_MCU_RESET_MS	2
#define MOTION_MCU_START_MS	80
/* Gap the microcontroller needs between frames */
#define MOTION_MCU_FRAME_GAP_US 2000

/*
 * Every transfer moves one frame each way: length, records, a zero byte and
 * the 8 bit sum of the bytes before it. Length counts the whole frame and
 * the rest of the frame is padding. A record is type, size and payload, with
 * size counting the type and size bytes too.
 */
#define MOTION_MCU_FRAME_SIZE	  59
#define MOTION_MCU_FRAME_OVERHEAD 3
#define MOTION_MCU_RECORDS_MAX_SIZE \
	(MOTION_MCU_FRAME_SIZE - MOTION_MCU_FRAME_OVERHEAD)
#define MOTION_MCU_RECORD_HEADER_SIZE 2

/* Record types */
#define MOTION_MCU_RECORD_SAMPLES	  0x02
#define MOTION_MCU_RECORD_BLOCK		  0x04
#define MOTION_MCU_RECORD_CONTROL	  0x06
#define MOTION_MCU_RECORD_DEVICE_INFO	  0x07 /* reply */
#define MOTION_MCU_RECORD_GET_DEVICE_INFO 0x0C
#define MOTION_MCU_RECORD_MODE		  0x0F
#define MOTION_MCU_RECORD_REJECTED	  0xFE /* reply */

/* Device info record: firmware version and hardware info, little endian */
#define MOTION_MCU_DEVICE_INFO_MIN_SIZE 24
#define MOTION_MCU_DEVICE_INFO_FIRMWARE 2
#define MOTION_MCU_DEVICE_INFO_HARDWARE 4

/*
 * Samples record: format, timestamp step, sequence (16 bits), entry flags
 * (32 bits, 4 per entry) and the entries. Each entry holds the parts its
 * flags name, in flag order, as little endian 16 bit words. They are offset
 * binary, only the magnetometer has signed ones.
 */
#define MOTION_MCU_SAMPLES_FORMAT      2
#define MOTION_MCU_SAMPLES_FLAGS       6
#define MOTION_MCU_SAMPLES_DATA	       10
#define MOTION_MCU_SAMPLES_MAX_ENTRIES 8
/* This format sends a second gyroscope reading after the first */
#define MOTION_MCU_FORMAT_TWO_GYROS    0

#define MOTION_MCU_ENTRY_STATUS BIT(0)
#define MOTION_MCU_ENTRY_GYRO	BIT(1)
#define MOTION_MCU_ENTRY_ACCEL	BIT(2)
#define MOTION_MCU_ENTRY_MAGN	BIT(3)

#define MOTION_MCU_STATUS_SIZE 4
#define MOTION_MCU_VECTOR_SIZE 6

/*
 * From this firmware version on the microcontroller sends samples on its
 * own, and needs a reset to run again once stopped. Older versions want a
 * samples record and an empty frame.
 */
#define MOTION_MCU_FIRMWARE_STREAMS 0x2000

/* Control record value that turns the sensors on */
#define MOTION_MCU_CONTROL_SENSORS 1

/* Mode record values */
#define MOTION_MCU_MODE_RUN_MAGN 0 /* With the magnetometer */
#define MOTION_MCU_MODE_RUN	 1
#define MOTION_MCU_MODE_STOP	 3

/* Replies come in later frames, empty frames to send while waiting */
#define MOTION_MCU_REPLY_TRIES 10

/*
 * Block record. The request has the block and whether to start or go on. The
 * reply has the block, its size and the offset of this part (16 bits each),
 * the length of this part and its bytes.
 */
#define MOTION_MCU_BLOCK_START	  0
#define MOTION_MCU_BLOCK_GO_ON	  1
#define MOTION_MCU_BLOCK_NUMBER	  2
#define MOTION_MCU_BLOCK_SIZE	  3
#define MOTION_MCU_BLOCK_OFFSET	  5
#define MOTION_MCU_BLOCK_LENGTH	  7
#define MOTION_MCU_BLOCK_DATA	  8
#define MOTION_MCU_BLOCK_MAX_SIZE 512
/* Frames for the largest block, with an empty one between two requests */
#define MOTION_MCU_BLOCK_TRIES	  64

/*
 * A calibration block: a header with the record count, then the records of
 * sensor, kind, format and four 32 bit words, the reference and x, y, z
 */
#define MOTION_CALIBRATION_HEADER_COUNT 10
#define MOTION_CALIBRATION_HEADER_SIZE	12
#define MOTION_CALIBRATION_RECORD_SIZE	20
#define MOTION_CALIBRATION_FORMAT_FLOAT 0 /* Else x, y, z are integers */

struct icm20608_setting {
	uint8_t reg;
	uint8_t value;
};

static const struct icm20608_setting icm20608_settings[] = {
	{ ICM20608_REG_USER_CTRL, ICM20608_USER_CTRL_I2C_IF_DIS },
	{ ICM20608_REG_CONFIG, ICM20608_DLPF_CFG_3 },
	{ ICM20608_REG_GYRO_CONFIG, ICM20608_GYRO_FS_2000DPS },
	{ ICM20608_REG_ACCEL_CONFIG2, ICM20608_A_DLPF_CFG_3 },
	{ ICM20608_REG_ACCEL_CONFIG, ICM20608_ACCEL_FS_4G },
	{ ICM20608_REG_SMPLRT_DIV, ICM20608_SMPLRT_DIV_500HZ },
	{ ICM20608_REG_PWR_MGMT_2, 0 },
	{ ICM20608_REG_INT_PIN_CFG, 0 },
	{ ICM20608_REG_INT_ENABLE, 0 },
	{ ICM20608_REG_FIFO_EN,
	  ICM20608_FIFO_EN_GYRO | ICM20608_FIFO_EN_ACCEL },
	{ ICM20608_REG_USER_CTRL, ICM20608_USER_CTRL_RUN },
};

/* True when the ICM-20608 sits on the bus, false for the microcontroller */

/* The ICM-20608 shifts bytes out MSB first, the bus LSB first */
static int icm20608_transfer(const uint8_t *tx, uint8_t *rx, size_t size)
{
	uint8_t out[SPI_TRANSFER_MAX_SIZE];
	size_t i;

	if (size > sizeof(out))
		return -1;

	for (i = 0; i < size; i++)
		out[i] = bitrev8(tx[i]);

	if (spi_transfer(SPI_BUS_MOTION, out, rx, size) < 0)
		return -1;

	for (i = 0; i < size; i++)
		rx[i] = bitrev8(rx[i]);

	return 0;
}

static int icm20608_write(uint8_t reg, uint8_t value)
{
	const uint8_t tx[2] = { reg, value };
	uint8_t rx[2];

	return icm20608_transfer(tx, rx, sizeof(tx));
}

/* Returns the register value, or -1 */
static int icm20608_read(uint8_t reg)
{
	const uint8_t tx[2] = { reg | ICM20608_READ, 0 };
	uint8_t rx[2];

	if (icm20608_transfer(tx, rx, sizeof(tx)) < 0)
		return -1;

	return rx[1];
}

/* icm20608_check_settings() finds out whether they went in */
static void icm20608_write_settings(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(icm20608_settings); i++) {
		icm20608_write(icm20608_settings[i].reg,
			       icm20608_settings[i].value);
	}
}

static bool icm20608_check_settings(void)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(icm20608_settings); i++) {
		uint8_t value = icm20608_settings[i].value;

		/* USER_CTRL is written twice, only the last value stays */
		if (icm20608_settings[i].reg == ICM20608_REG_USER_CTRL) {
			value = ICM20608_USER_CTRL_RUN &
				~ICM20608_USER_CTRL_RESETS;
		}

		if (icm20608_read(icm20608_settings[i].reg) != value)
			return false;
	}

	return icm20608_read(ICM20608_REG_PWR_MGMT_1) ==
	       (ICM20608_PWR_MGMT_1_SLEEP | ICM20608_PWR_MGMT_1_CLKSEL_AUTO);
}

/* Set the sensor up and leave it asleep */
static int icm20608_init(void)
{
	int tries;

	mdelay(ICM20608_POWER_UP_MS);
	spi_init_bytes(SPI_BUS_MOTION, ICM20608_CLOCK_DIV);

	for (tries = 0; tries < ICM20608_INIT_TRIES; tries++) {
		icm20608_write(ICM20608_REG_PWR_MGMT_1,
			       ICM20608_PWR_MGMT_1_CLKSEL_AUTO);
		mdelay(ICM20608_WAKE_MS);

		if (icm20608_read(ICM20608_REG_WHO_AM_I) ==
		    ICM20608_WHO_AM_I_VALUE) {
			icm20608_write_settings();
			icm20608_write(ICM20608_REG_PWR_MGMT_1,
				       ICM20608_PWR_MGMT_1_SLEEP |
					       ICM20608_PWR_MGMT_1_CLKSEL_AUTO);
			mdelay(ICM20608_WAKE_MS);

			if (icm20608_check_settings())
				return 0;
		}

		icm20608_write(ICM20608_REG_PWR_MGMT_1,
			       ICM20608_PWR_MGMT_1_DEVICE_RESET);
		mdelay(ICM20608_RESET_MS);
	}

	return -1;
}

static int icm20608_reset_fifo(void)
{
	if (icm20608_write(ICM20608_REG_FIFO_EN, 0) < 0 ||
	    icm20608_write(ICM20608_REG_USER_CTRL,
			   ICM20608_USER_CTRL_I2C_IF_DIS) < 0 ||
	    icm20608_write(ICM20608_REG_USER_CTRL,
			   ICM20608_USER_CTRL_I2C_IF_DIS |
				   ICM20608_USER_CTRL_FIFO_RST) < 0 ||
	    icm20608_write(ICM20608_REG_USER_CTRL,
			   ICM20608_USER_CTRL_FIFO_EN |
				   ICM20608_USER_CTRL_I2C_IF_DIS) < 0) {
		return -1;
	}

	return icm20608_write(ICM20608_REG_FIFO_EN,
			      ICM20608_FIFO_EN_GYRO | ICM20608_FIFO_EN_ACCEL);
}

static int icm20608_start(void)
{
	if (icm20608_write(ICM20608_REG_PWR_MGMT_1,
			   ICM20608_PWR_MGMT_1_CLKSEL_AUTO) < 0) {
		return -1;
	}
	mdelay(ICM20608_START_MS);

	return icm20608_reset_fifo();
}

static int icm20608_stop(void)
{
	int ret;

	ret = icm20608_write(ICM20608_REG_PWR_MGMT_1,
			     ICM20608_PWR_MGMT_1_SLEEP |
				     ICM20608_PWR_MGMT_1_CLKSEL_AUTO);
	mdelay(ICM20608_WAKE_MS);

	return ret;
}

static int icm20608_read_fifo(struct motion_sample *samples, int max)
{
	uint8_t tx[SPI_TRANSFER_MAX_SIZE] = {
		ICM20608_REG_FIFO_COUNTH | ICM20608_READ,
	};
	uint8_t rx[SPI_TRANSFER_MAX_SIZE];
	int count, i, j;

	if (icm20608_transfer(tx, rx, 3) < 0)
		return -1;

	count = ((rx[1] << 8) | rx[2]) & ICM20608_FIFO_COUNT_MASK;

	/*
	 * A full FIFO overwrites its oldest bytes. The size is no multiple of
	 * a sample, so the samples lose their alignment.
	 */
	if (count >= ICM20608_FIFO_SIZE)
		return icm20608_reset_fifo() < 0 ? -1 : 0;

	count /= ICM20608_FIFO_SAMPLE_SIZE;
	count = min(count, max);
	count = min(count, ICM20608_FIFO_MAX_SAMPLES);
	if (count <= 0)
		return 0;

	tx[0] = ICM20608_REG_FIFO_R_W | ICM20608_READ;
	if (icm20608_transfer(tx, rx, 1 + count * ICM20608_FIFO_SAMPLE_SIZE) <
	    0) {
		return -1;
	}

	for (i = 0; i < count; i++) {
		const uint8_t *data = &rx[1 + i * ICM20608_FIFO_SAMPLE_SIZE];

		samples[i].flags = MOTION_SAMPLE_ACCEL | MOTION_SAMPLE_GYRO;
		for (j = 0; j < 3; j++) {
			samples[i].accel[j] =
				(int16_t)be_u16_load(&data[2 * j]);
			samples[i].gyro[j] =
				(int16_t)be_u16_load(&data[6 + 2 * j]);
		}
	}

	return count;
}

static int motion_mcu_reset(void)
{
	if (syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 0) < 0)
		return -1;
	mdelay(MOTION_MCU_RESET_MS);
	if (syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 1) < 0)
		return -1;
	mdelay(MOTION_MCU_START_MS);

	return 0;
}

/*
 * Send records, size bytes of them, and take the frame that comes back.
 * Returns the reply length, zero for an empty reply, or -1.
 */
static int motion_mcu_transfer(struct motion_device *dev,
			       const uint8_t *records, size_t size,
			       uint8_t *reply)
{
	uint8_t frame[MOTION_MCU_FRAME_SIZE] = {};
	size_t length = size + MOTION_MCU_FRAME_OVERHEAD;
	uint8_t sum = 0;
	size_t i;
	int ret;

	if (size > MOTION_MCU_RECORDS_MAX_SIZE)
		return -1;

	frame[0] = length;
	for (i = 0; i < size; i++)
		frame[1 + i] = records[i];
	for (i = 0; i < length - 1; i++)
		sum += frame[i];
	frame[length - 1] = sum;

	while (timer_get_us() - dev->last_frame_us < MOTION_MCU_FRAME_GAP_US)
		;
	ret = spi_transfer(SPI_BUS_MOTION, frame, reply, sizeof(frame));
	dev->last_frame_us = timer_get_us();
	if (ret < 0)
		return -1;

	length = reply[0];
	if (!length)
		return 0;
	if (length < MOTION_MCU_FRAME_OVERHEAD || length > sizeof(frame))
		return -1;

	sum = 0;
	for (i = 0; i < length - 1; i++)
		sum += reply[i];
	if (reply[length - 1] != sum)
		return -1;

	return length;
}

/* Returns the first record of a type in a reply, or nullptr */
static const uint8_t *motion_mcu_find(const uint8_t *reply, int length,
				      uint8_t type)
{
	const uint8_t *record = &reply[1];
	int left = length - 1;

	while (left > 1 && record[0]) {
		const uint8_t size = record[1];

		if (size < MOTION_MCU_RECORD_HEADER_SIZE || size > left)
			return nullptr;
		if (record[0] == type)
			return record;

		record += size;
		left -= size;
	}

	return nullptr;
}

static int motion_mcu_send_record(struct motion_device *dev, uint8_t type,
				  uint8_t value)
{
	const uint8_t record[MOTION_MCU_RECORD_HEADER_SIZE + 1] = {
		type,
		sizeof(record),
		value,
	};
	uint8_t reply[MOTION_MCU_FRAME_SIZE];

	return motion_mcu_transfer(dev, record, sizeof(record), reply) < 0 ? -1
									   : 0;
}

static int motion_mcu_read_device_info(struct motion_device *dev)
{
	const uint8_t request[MOTION_MCU_RECORD_HEADER_SIZE] = {
		MOTION_MCU_RECORD_GET_DEVICE_INFO,
		sizeof(request),
	};
	uint8_t reply[MOTION_MCU_FRAME_SIZE];
	const uint8_t *info;
	int tries, length;

	length = motion_mcu_transfer(dev, request, sizeof(request), reply);

	for (tries = 0; tries < MOTION_MCU_REPLY_TRIES; tries++) {
		if (length > 0) {
			if (motion_mcu_find(reply, length,
					    MOTION_MCU_RECORD_REJECTED)) {
				return -1;
			}

			info = motion_mcu_find(reply, length,
					       MOTION_MCU_RECORD_DEVICE_INFO);
			if (info) {
				if (info[1] < MOTION_MCU_DEVICE_INFO_MIN_SIZE)
					return -1;

				dev->info.firmware_version = le_u16_load(
					&info[MOTION_MCU_DEVICE_INFO_FIRMWARE]);
				dev->info.hardware_info = le_u16_load(
					&info[MOTION_MCU_DEVICE_INFO_HARDWARE]);
				return 0;
			}
		}

		length = motion_mcu_transfer(dev, nullptr, 0, reply);
	}

	return -1;
}

static int motion_mcu_init(struct motion_device *dev)
{
	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_MOTION_OUT,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_MOTION_IN,
			   GPIO_PORT_MODE_INPUT);

	spi_init_bytes(SPI_BUS_MOTION, MOTION_MCU_CLOCK_DIV);

	gpio_port_set(GPIO_BUS_0, GPIO_PORT_MOTION_OUT);
	if (motion_mcu_reset() < 0)
		return -1;

	dev->last_frame_us = timer_get_us();

	if (motion_mcu_read_device_info(dev) < 0 ||
	    motion_mcu_send_record(dev, MOTION_MCU_RECORD_CONTROL,
				   MOTION_MCU_CONTROL_SENSORS) < 0 ||
	    motion_mcu_send_record(dev, MOTION_MCU_RECORD_MODE,
				   MOTION_MCU_MODE_STOP) < 0) {
		return -1;
	}

	dev->stopped = true;

	return 0;
}

int motion_init(struct motion_device *dev)
{
	*dev = (struct motion_device){};
	dev->info.sensor = board_get()->motion;

	if (syscon_motion_set_power(true) < 0)
		return -1;

	if (dev->info.sensor == MOTION_SENSOR_ICM20608)
		return icm20608_init();

	return motion_mcu_init(dev);
}

static bool motion_mcu_streams(const struct motion_device *dev)
{
	return dev->info.firmware_version >= MOTION_MCU_FIRMWARE_STREAMS;
}

static int motion_mcu_wake(struct motion_device *dev)
{
	uint8_t reply[MOTION_MCU_FRAME_SIZE];

	if (!dev->stopped)
		return 0;

	if (motion_mcu_streams(dev)) {
		if (motion_mcu_reset() < 0)
			return -1;
	} else if (motion_mcu_transfer(dev, nullptr, 0, reply) < 0) {
		return -1;
	}

	dev->stopped = false;
	return 0;
}

static uint8_t motion_mcu_run_mode(const struct motion_device *dev)
{
	return dev->magnetometer ? MOTION_MCU_MODE_RUN_MAGN
				 : MOTION_MCU_MODE_RUN;
}

static int motion_mcu_start(struct motion_device *dev)
{
	if (motion_mcu_wake(dev) < 0)
		return -1;

	return motion_mcu_send_record(dev, MOTION_MCU_RECORD_MODE,
				      motion_mcu_run_mode(dev));
}

static int motion_mcu_stop(struct motion_device *dev)
{
	if (dev->stopped)
		return 0;

	dev->stopped = true;
	return motion_mcu_send_record(dev, MOTION_MCU_RECORD_MODE,
				      MOTION_MCU_MODE_STOP);
}

static void motion_mcu_vector(const uint8_t *data, int16_t *vector)
{
	int i;

	for (i = 0; i < 3; i++)
		vector[i] = (int16_t)(le_u16_load(&data[2 * i]) ^ 0x8000);
}

static int motion_mcu_decode(const uint8_t *record,
			     struct motion_sample *samples, int max)
{
	const uint8_t *data = &record[MOTION_MCU_SAMPLES_DATA];
	const bool two_gyros = record[MOTION_MCU_SAMPLES_FORMAT] ==
			       MOTION_MCU_FORMAT_TWO_GYROS;
	uint32_t flags;
	int left, entry, count = 0;

	if (record[1] < MOTION_MCU_SAMPLES_DATA)
		return -1;

	left = record[1] - MOTION_MCU_SAMPLES_DATA;
	flags = le_u32_load(&record[MOTION_MCU_SAMPLES_FLAGS]);

	for (entry = 0; entry < MOTION_MCU_SAMPLES_MAX_ENTRIES && count < max;
	     entry++) {
		const uint8_t parts = (flags >> (4 * entry)) & 0xF;
		struct motion_sample *sample = &samples[count];
		int size = 0;

		if (parts & MOTION_MCU_ENTRY_STATUS)
			size += MOTION_MCU_STATUS_SIZE;
		if (parts & MOTION_MCU_ENTRY_GYRO)
			size += (two_gyros ? 2 : 1) * MOTION_MCU_VECTOR_SIZE;
		if (parts & MOTION_MCU_ENTRY_ACCEL)
			size += MOTION_MCU_VECTOR_SIZE;
		if (parts & MOTION_MCU_ENTRY_MAGN)
			size += MOTION_MCU_VECTOR_SIZE;
		if (!size || size > left)
			break;
		left -= size;

		sample->flags = 0;
		if (parts & MOTION_MCU_ENTRY_STATUS)
			data += MOTION_MCU_STATUS_SIZE;
		if (parts & MOTION_MCU_ENTRY_GYRO) {
			motion_mcu_vector(data, sample->gyro);
			sample->flags |= MOTION_SAMPLE_GYRO;
			data += (two_gyros ? 2 : 1) * MOTION_MCU_VECTOR_SIZE;
		}
		if (parts & MOTION_MCU_ENTRY_ACCEL) {
			motion_mcu_vector(data, sample->accel);
			sample->flags |= MOTION_SAMPLE_ACCEL;
			data += MOTION_MCU_VECTOR_SIZE;
		}
		if (parts & MOTION_MCU_ENTRY_MAGN) {
			for (int i = 0; i < 3; i++) {
				sample->magn[i] =
					(int16_t)le_u16_load(&data[2 * i]);
			}
			sample->flags |= MOTION_SAMPLE_MAGN;
			data += MOTION_MCU_VECTOR_SIZE;
		}

		if (sample->flags)
			count++;
	}

	return count;
}

static int motion_mcu_read(struct motion_device *dev,
			   struct motion_sample *samples, int max)
{
	const uint8_t request[] = {
		MOTION_MCU_RECORD_SAMPLES, MOTION_MCU_RECORD_HEADER_SIZE,
		MOTION_MCU_RECORD_MODE,	   MOTION_MCU_RECORD_HEADER_SIZE + 1,
		motion_mcu_run_mode(dev),
	};
	uint8_t reply[MOTION_MCU_FRAME_SIZE];
	const uint8_t *record;
	size_t skip;
	int length;

	if (motion_mcu_wake(dev) < 0)
		return -1;

	/* Newer firmware only needs the mode record */
	skip = motion_mcu_streams(dev) ? MOTION_MCU_RECORD_HEADER_SIZE : 0;

	length = motion_mcu_transfer(dev, &request[skip],
				     sizeof(request) - skip, reply);
	if (length <= 0)
		return length;

	record = motion_mcu_find(reply, length, MOTION_MCU_RECORD_SAMPLES);
	if (!record)
		return 0;

	return motion_mcu_decode(record, samples, max);
}

void motion_get_info(const struct motion_device *dev, struct motion_info *info)
{
	*info = dev->info;
}

int motion_fini(const struct motion_device *dev)
{
	int ret = 0;

	if (dev->info.sensor != MOTION_SENSOR_ICM20608) {
		ret = syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 0);
		gpio_port_clear(GPIO_BUS_0, GPIO_PORT_MOTION_OUT);
	}

	/* Off even when the reset failed */
	if (syscon_motion_set_power(false) < 0)
		return -1;
	return ret;
}

int motion_start(struct motion_device *dev)
{
	if (dev->info.sensor == MOTION_SENSOR_ICM20608)
		return icm20608_start();

	return motion_mcu_start(dev);
}

int motion_stop(struct motion_device *dev)
{
	if (dev->info.sensor == MOTION_SENSOR_ICM20608)
		return icm20608_stop();

	return motion_mcu_stop(dev);
}

int motion_read(struct motion_device *dev, struct motion_sample *samples,
		int max)
{
	if (dev->info.sensor == MOTION_SENSOR_ICM20608)
		return icm20608_read_fifo(samples, max);

	return motion_mcu_read(dev, samples, max);
}

int motion_set_magnetometer(struct motion_device *dev, bool on)
{
	if (dev->info.sensor != MOTION_SENSOR_MCU)
		return -1;

	dev->magnetometer = on;
	return 0;
}

/* Returns the size of the block, or -1 */
static int motion_mcu_read_block(struct motion_device *dev, uint8_t block,
				 uint8_t *data, int max)
{
	uint8_t request[MOTION_MCU_RECORD_HEADER_SIZE + 2] = {
		MOTION_MCU_RECORD_BLOCK,
		sizeof(request),
		block,
		MOTION_MCU_BLOCK_START,
	};
	uint8_t reply[MOTION_MCU_FRAME_SIZE];
	int length, tries, got = 0;

	length = motion_mcu_transfer(dev, request, sizeof(request), reply);
	request[3] = MOTION_MCU_BLOCK_GO_ON;

	for (tries = 0; tries < MOTION_MCU_BLOCK_TRIES; tries++) {
		const uint8_t *record = nullptr;

		if (length > 0) {
			record = motion_mcu_find(reply, length,
						 MOTION_MCU_RECORD_BLOCK);
		}
		if (record && record[1] >= MOTION_MCU_BLOCK_DATA &&
		    record[MOTION_MCU_BLOCK_NUMBER] == block) {
			const int size =
				le_u16_load(&record[MOTION_MCU_BLOCK_SIZE]);
			const int offset =
				le_u16_load(&record[MOTION_MCU_BLOCK_OFFSET]);
			const int part = record[MOTION_MCU_BLOCK_LENGTH];

			if (offset != got || got + part > min(size, max) ||
			    MOTION_MCU_BLOCK_DATA + part > record[1]) {
				return -1;
			}
			memcpy(&data[got], &record[MOTION_MCU_BLOCK_DATA],
			       part);
			got += part;
			if (got == size)
				return size;
		}

		/* An empty frame, then the request, by turns */
		length = motion_mcu_transfer(
			dev, request, tries & 1 ? sizeof(request) : 0, reply);
	}

	return -1;
}

int motion_read_calibration(struct motion_device *dev, uint8_t block,
			    struct motion_calibration_record *records, int max)
{
	uint8_t data[MOTION_MCU_BLOCK_MAX_SIZE];
	int size, count, i, j;

	if (dev->info.sensor != MOTION_SENSOR_MCU || motion_mcu_streams(dev) ||
	    motion_mcu_wake(dev) < 0) {
		return -1;
	}

	size = motion_mcu_read_block(dev, block, data, sizeof(data));
	if (size < MOTION_CALIBRATION_HEADER_SIZE)
		return -1;

	count = le_u16_load(&data[MOTION_CALIBRATION_HEADER_COUNT]);
	count = min(count, (size - MOTION_CALIBRATION_HEADER_SIZE) /
				   MOTION_CALIBRATION_RECORD_SIZE);
	count = min(count, max);

	for (i = 0; i < count; i++) {
		const uint8_t *record =
			&data[MOTION_CALIBRATION_HEADER_SIZE +
			      i * MOTION_CALIBRATION_RECORD_SIZE];
		uint32_t word = le_u32_load(&record[4]);

		records[i].sensor = record[1];
		records[i].kind = record[2];
		memcpy(&records[i].reference, &word, sizeof(word));
		for (j = 0; j < 3; j++) {
			word = le_u32_load(&record[8 + 4 * j]);
			if (record[3] == MOTION_CALIBRATION_FORMAT_FLOAT) {
				memcpy(&records[i].values[j], &word,
				       sizeof(word));
			} else {
				records[i].values[j] = (int32_t)word;
			}
		}
	}

	return count;
}
