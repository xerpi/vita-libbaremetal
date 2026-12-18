/* SPDX-License-Identifier: MIT */
#include "motion.h"
#include "gpio.h"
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
#define ICM20608_CLOCK_DIV 3

#define ICM20608_POWER_UP_MS 100
#define ICM20608_RESET_MS    100
#define ICM20608_WAKE_MS     5
#define ICM20608_START_MS    100
#define ICM20608_INIT_TRIES  2

/* Bus clock divider for the microcontroller */
#define MOTION_MCU_CLOCK_DIV 6

/* Reset pulse of the microcontroller, then the time it takes to start */
#define MOTION_MCU_RESET_MS 2
#define MOTION_MCU_START_MS 80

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
static bool g_direct;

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
	uint8_t tx[2] = { reg, value };
	uint8_t rx[2];

	return icm20608_transfer(tx, rx, sizeof(tx));
}

/* Returns the register value, or -1 */
static int icm20608_read(uint8_t reg)
{
	uint8_t tx[2] = { reg | ICM20608_READ, 0 };
	uint8_t rx[2];

	if (icm20608_transfer(tx, rx, sizeof(tx)) < 0)
		return -1;

	return rx[1];
}

static int icm20608_write_settings(void)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(icm20608_settings); i++) {
		if (icm20608_write(icm20608_settings[i].reg,
				   icm20608_settings[i].value) < 0)
			return -1;
	}

	return 0;
}

static bool icm20608_check_settings(void)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(icm20608_settings); i++) {
		uint8_t value = icm20608_settings[i].value;

		/* USER_CTRL is written twice, only the last value stays */
		if (icm20608_settings[i].reg == ICM20608_REG_USER_CTRL)
			value = ICM20608_USER_CTRL_RUN &
				~ICM20608_USER_CTRL_RESETS;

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
				   ICM20608_USER_CTRL_I2C_IF_DIS) < 0)
		return -1;

	return icm20608_write(ICM20608_REG_FIFO_EN,
			      ICM20608_FIFO_EN_GYRO | ICM20608_FIFO_EN_ACCEL);
}

static int icm20608_start(void)
{
	if (icm20608_write(ICM20608_REG_PWR_MGMT_1,
			   ICM20608_PWR_MGMT_1_CLKSEL_AUTO) < 0)
		return -1;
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
	uint8_t tx[SPI_TRANSFER_MAX_SIZE] = { ICM20608_REG_FIFO_COUNTH |
					      ICM20608_READ };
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
	if (count > max)
		count = max;
	if (count > ICM20608_FIFO_MAX_SAMPLES)
		count = ICM20608_FIFO_MAX_SAMPLES;
	if (count <= 0)
		return 0;

	tx[0] = ICM20608_REG_FIFO_R_W | ICM20608_READ;
	if (icm20608_transfer(tx, rx, 1 + count * ICM20608_FIFO_SAMPLE_SIZE) <
	    0)
		return -1;

	for (i = 0; i < count; i++) {
		const uint8_t *data = &rx[1 + i * ICM20608_FIFO_SAMPLE_SIZE];

		samples[i].flags = MOTION_SAMPLE_ACCEL | MOTION_SAMPLE_GYRO;
		for (j = 0; j < 3; j++) {
			samples[i].accel[j] =
				(int16_t)be_uint16_t_load(&data[2 * j]);
			samples[i].gyro[j] =
				(int16_t)be_uint16_t_load(&data[6 + 2 * j]);
		}
	}

	return count;
}

static void motion_mcu_reset(void)
{
	syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 0);
	mdelay(MOTION_MCU_RESET_MS);
	syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 1);
	mdelay(MOTION_MCU_START_MS);
}

static int motion_mcu_init(void)
{
	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_MOTION_OUT,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_MOTION_IN,
			   GPIO_PORT_MODE_INPUT);

	spi_init_bytes(SPI_BUS_MOTION, MOTION_MCU_CLOCK_DIV);

	gpio_port_set(GPIO_BUS_0, GPIO_PORT_MOTION_OUT);
	motion_mcu_reset();

	return 0;
}

int motion_init(void)
{
	g_direct = (syscon_get_hardware_info() &
		    SYSCON_HARDWARE_INFO_MODEL_MASK) ==
		   SYSCON_HARDWARE_INFO_MODEL_VITA2K_LATE;

	if (syscon_motion_set_power(true) < 0)
		return -1;

	if (g_direct)
		return icm20608_init();

	return motion_mcu_init();
}

void motion_fini(void)
{
	if (!g_direct) {
		syscon_ctrl_device_reset(SYSCON_DEVICE_MOTION, 0);
		gpio_port_clear(GPIO_BUS_0, GPIO_PORT_MOTION_OUT);
	}

	syscon_motion_set_power(false);
}

int motion_start(void)
{
	if (g_direct)
		return icm20608_start();

	return -1;
}

int motion_stop(void)
{
	if (g_direct)
		return icm20608_stop();

	return -1;
}

int motion_read(struct motion_sample *samples, int max)
{
	if (g_direct)
		return icm20608_read_fifo(samples, max);

	return -1;
}
