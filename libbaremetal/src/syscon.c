/* SPDX-License-Identifier: MIT */
#include "syscon.h"
#include "board.h"
#include "pervasive.h"
#include "spi.h"
#include "gpio.h"
#include "utils.h"
#include "smc.h"
#include "libc.h"
#include "timer.h"

/* Packet layout */
#define SYSCON_TX_HEADER_SIZE 3 /* command (16 bits), length */
#define SYSCON_TX_MAX_SIZE    32
#define SYSCON_RX_HEADER_SIZE 4 /* status (16 bits), length, result */
#define SYSCON_RX_STATUS      0
#define SYSCON_RX_LENGTH      2 /* result, data and checksum */
#define SYSCON_RX_RESULT      3
#define SYSCON_RX_MAX_SIZE    128

#define SYSCON_PARAMS_MAX_SIZE (SYSCON_TX_MAX_SIZE - SYSCON_TX_HEADER_SIZE - 1)
#define SYSCON_REPLY_MAX_SIZE  (SYSCON_RX_MAX_SIZE - SYSCON_RX_HEADER_SIZE)

/* Commands with this bit in the low byte run in the background */
#define SYSCON_CMD_BACKGROUND BIT(7)

/* Any command: syscon could not take the packet, send it again */
#define SYSCON_RESULT_RESEND BIT(6)
/* Nonzero when the command failed */
#define SYSCON_RESULT_ERROR  0x3F
/* Background commands: still running, send the packet again for the result */
#define SYSCON_RESULT_BUSY   0x80
#define SYSCON_RESULT_RETRY  0x81

/* Gaps syscon needs after a transfer before it takes the next packet */
#define SYSCON_PACKET_DELAY_US		  4
#define SYSCON_BACKGROUND_PACKET_DELAY_US 4000
#define SYSCON_RESEND_DELAY_US		  20000

/*
 * How long syscon can answer a command as busy. A supply stays off for a while
 * after a power off, up to 1.15 s on the game card slot, and a power on is busy
 * until then.
 */
#define SYSCON_BUSY_TIMEOUT_MS 2000

/* 0 degrees Celsius in the unit of the gauge, 0.1 K */
#define SYSCON_BATTERY_TEMP_ZERO 2731

/* How long the device can keep running after syscon took a cold reset */
#define SYSCON_COLD_RESET_WAIT_MS 1000

/* How many times syscon_init() sends each command before giving up */
#define SYSCON_INIT_TRIES 10

static uint32_t g_baryon_version;
static uint32_t g_hardware_info;
static uint8_t g_hardware_flags[SYSCON_HARDWARE_FLAGS_SIZE];
static uint32_t g_last_transfer_us;

/* Wait until us microseconds have passed since the last transfer ended */
static void syscon_wait_since_transfer(uint32_t us)
{
	while (timer_get_us() - g_last_transfer_us < us)
		;
}

static bool syscon_raw_write(const uint8_t *packet, size_t size)
{
	bool ok;

	gpio_port_clear(GPIO_BUS_0, GPIO_PORT_SYSCON_OUT);
	ok = spi_write(SPI_BUS_SYSCON, packet, size);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_SYSCON_OUT);

	return ok;
}

/* Returns how many bytes syscon sent, or -1 if it never answered */
static int syscon_raw_read(uint8_t *buffer, size_t size)
{
	if (!POLL_UNTIL(gpio_query_intr(GPIO_BUS_0, GPIO_PORT_SYSCON_IN),
			POLL_TRIES)) {
		gpio_port_clear(GPIO_BUS_0, GPIO_PORT_SYSCON_OUT);
		g_last_transfer_us = timer_get_us();
		return -1;
	}

	gpio_ack_intr(GPIO_BUS_0, GPIO_PORT_SYSCON_IN);

	size = spi_read(SPI_BUS_SYSCON, buffer, size);

	gpio_port_clear(GPIO_BUS_0, GPIO_PORT_SYSCON_OUT);
	g_last_transfer_us = timer_get_us();

	return size;
}

/* Returns the number of data bytes of a well formed reply, or -1 */
static int syscon_check_reply(const uint8_t *rx, int received)
{
	uint8_t sum = 0;
	int length, i;

	if (received < SYSCON_RX_HEADER_SIZE)
		return -1;

	length = rx[SYSCON_RX_LENGTH];
	if (length < 2 || length + 3 > received)
		return -1;

	for (i = 0; i < length + 2; i++)
		sum += rx[i];
	if (rx[length + 2] != (uint8_t)~sum)
		return -1;

	return length - 2;
}

static bool syscon_must_resend(uint16_t cmd, uint8_t result)
{
	if (result & SYSCON_RESULT_RESEND)
		return true;

	return (cmd & SYSCON_CMD_BACKGROUND) &&
	       (result == SYSCON_RESULT_BUSY || result == SYSCON_RESULT_RETRY);
}

/* syscon_cmd(), also giving the status byte of the reply when status is set */
static int syscon_cmd_status(uint16_t cmd, const void *params,
			     size_t params_size, void *reply, size_t reply_size,
			     uint8_t *status)
{
	uint8_t tx[SYSCON_TX_MAX_SIZE];
	uint8_t rx[SYSCON_RX_MAX_SIZE];
	const uint8_t *p = params;
	const size_t tx_size = SYSCON_TX_HEADER_SIZE + params_size;
	size_t length, i;
	int received, data_size;
	uint32_t start;
	uint8_t sum, result;
	bool sent;

	if (params_size > SYSCON_PARAMS_MAX_SIZE ||
	    reply_size > SYSCON_REPLY_MAX_SIZE) {
		return -1;
	}

	/* Callers read the reply even when the command fails */
	if (reply_size)
		memset(reply, 0, reply_size);

	tx[0] = cmd & 0xFF;
	tx[1] = cmd >> 8;
	tx[2] = params_size + 1;
	for (i = 0; i < params_size; i++)
		tx[SYSCON_TX_HEADER_SIZE + i] = p[i];

	sum = 0;
	for (i = 0; i < tx_size; i++)
		sum += tx[i];
	tx[tx_size] = ~sum;

	syscon_wait_since_transfer(cmd & SYSCON_CMD_BACKGROUND
					   ? SYSCON_BACKGROUND_PACKET_DELAY_US
					   : SYSCON_PACKET_DELAY_US);

	start = timer_get_us();
	for (;;) {
		sent = syscon_raw_write(tx, tx_size + 1);
		/* Read even after a failed write, that ends the transfer */
		received = syscon_raw_read(rx, sizeof(rx));
		if (!sent)
			return -1;
		received = min(received, (int)sizeof(rx));
		data_size = syscon_check_reply(rx, received);
		if (data_size < 0)
			return -1;
		result = rx[SYSCON_RX_RESULT];
		if (!syscon_must_resend(cmd, result))
			break;
		if (timer_get_us() - start >= SYSCON_BUSY_TIMEOUT_MS * 1000)
			return -1;
		syscon_wait_since_transfer(SYSCON_RESEND_DELAY_US);
	}

	if (result & SYSCON_RESULT_ERROR)
		return -1;

	if (status)
		*status = rx[SYSCON_RX_STATUS];

	length = data_size;
	length = min(length, reply_size);
	if (length)
		memcpy(reply, &rx[SYSCON_RX_HEADER_SIZE], length);

	return 0;
}

int syscon_cmd(uint16_t cmd, const void *params, size_t params_size,
	       void *reply, size_t reply_size)
{
	return syscon_cmd_status(cmd, params, params_size, reply, reply_size,
				 nullptr);
}

static int syscon_init_cmd(uint16_t cmd, const void *params, size_t params_size,
			   void *reply, size_t reply_size)
{
	int tries = SYSCON_INIT_TRIES;
	int ret;

	do {
		ret = syscon_cmd(cmd, params, params_size, reply, reply_size);
	} while (ret < 0 && --tries);

	return ret;
}

int syscon_init(void)
{
	uint8_t config[2] = {};

	spi_init(SPI_BUS_SYSCON);

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_SYSCON_OUT,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_SYSCON_IN,
			   GPIO_PORT_MODE_INPUT);
	/* Low while syscon works on a command, it rises when the reply is ready */
	gpio_set_intr_mode(GPIO_BUS_0, GPIO_PORT_SYSCON_IN,
			   GPIO_INT_MODE_RISING_EDGE);

	if (syscon_init_cmd(SYSCON_CMD_GET_BARYON_VERSION, nullptr, 0,
			    &g_baryon_version, sizeof(g_baryon_version)) < 0) {
		return -1;
	}

	if (g_baryon_version > 0x1000003)
		config[0] = 0x12;
	else if (g_baryon_version > 0x70501)
		config[0] = 2;
	if (config[0]) {
		syscon_init_cmd(SYSCON_CMD_SET_UNK_080, config, sizeof(config),
				nullptr, 0);
	}

	if (syscon_init_cmd(SYSCON_CMD_GET_HARDWARE_INFO, nullptr, 0,
			    &g_hardware_info, sizeof(g_hardware_info)) < 0) {
		return -1;
	}
	syscon_init_cmd(SYSCON_CMD_GET_HARDWARE_FLAGS, nullptr, 0,
			g_hardware_flags, sizeof(g_hardware_flags));

	return 0;
}

int syscon_scratchpad_read(uint16_t offset, void *buffer, size_t size)
{
	uint8_t params[3];

	if (!size || size > SYSCON_SCRATCHPAD_MAX_TRANSFER ||
	    offset + size > SYSCON_SCRATCHPAD_SIZE) {
		return -1;
	}

	params[0] = offset & 0xFF;
	params[1] = offset >> 8;
	params[2] = size;

	return syscon_cmd(SYSCON_CMD_SCRATCHPAD_READ, params, sizeof(params),
			  buffer, size);
}

int syscon_scratchpad_write(uint16_t offset, const void *buffer, size_t size)
{
	uint8_t params[3 + SYSCON_SCRATCHPAD_MAX_TRANSFER];

	if (!size || size > SYSCON_SCRATCHPAD_MAX_TRANSFER ||
	    offset + size > SYSCON_SCRATCHPAD_SIZE) {
		return -1;
	}

	params[0] = offset & 0xFF;
	params[1] = offset >> 8;
	params[2] = size;
	memcpy(&params[3], buffer, size);

	return syscon_cmd(SYSCON_CMD_SCRATCHPAD_WRITE, params, 3 + size,
			  nullptr, 0);
}

uint32_t syscon_get_baryon_version(void)
{
	return g_baryon_version;
}

uint32_t syscon_get_hardware_info(void)
{
	return g_hardware_info;
}

const uint8_t *syscon_get_hardware_flags(void)
{
	return g_hardware_flags;
}

int syscon_rtc_get_count(uint32_t *count)
{
	return syscon_cmd(SYSCON_CMD_RTC_GET_COUNT, nullptr, 0, count,
			  sizeof(*count));
}

int syscon_rtc_get_time(uint64_t *time_us)
{
	uint8_t base[SYSCON_SCRATCHPAD_RTC_BASE_SIZE];
	uint64_t base_raw = 0;
	uint32_t count;

	if (syscon_scratchpad_read(SYSCON_SCRATCHPAD_RTC_BASE, base,
				   sizeof(base)) < 0 ||
	    syscon_rtc_get_count(&count) < 0) {
		return -1;
	}

	for (size_t i = sizeof(base); i > 0; i--)
		base_raw = (base_raw << 8) | base[i - 1];
	if (!base_raw)
		return -1;

	*time_us = (base_raw << SYSCON_RTC_BASE_SHIFT) +
		   (uint64_t)count * SYSCON_RTC_COUNT_US;
	return 0;
}

/* Days from 0000-03-01 to 0001-01-01, where the clock counts from */
#define SYSCON_RTC_DAYS_FROM_MARCH_0 306

/*
 * Count the days from 0000-03-01, so that the leap day ends each year, and
 * take the date from them after Howard Hinnant's chrono algorithms
 */
void syscon_rtc_to_date(uint64_t time_us, struct syscon_rtc_date *date)
{
	const uint64_t secs = time_us / 1000000;
	const uint32_t day_secs = secs % 86400;
	const uint32_t days = secs / 86400 + SYSCON_RTC_DAYS_FROM_MARCH_0;
	const uint32_t era = days / 146097;
	const uint32_t doe = days - era * 146097;
	const uint32_t yoe =
		(doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const uint32_t mp = (5 * doy + 2) / 153;

	date->day = doy - (153 * mp + 2) / 5 + 1;
	date->month = mp < 10 ? mp + 3 : mp - 9;
	date->year = yoe + era * 400 + (date->month <= 2);
	date->hour = day_secs / 3600;
	date->minute = day_secs / 60 % 60;
	date->second = day_secs % 60;
}

int syscon_rtc_set_count(uint32_t count)
{
	return syscon_cmd(SYSCON_CMD_RTC_SET_COUNT, &count, sizeof(count),
			  nullptr, 0);
}

int syscon_rtc_set_time(uint64_t time_us)
{
	const uint64_t base_raw = time_us >> SYSCON_RTC_BASE_SHIFT;
	uint8_t base[SYSCON_SCRATCHPAD_RTC_BASE_SIZE];
	uint32_t count, carry;

	if (syscon_rtc_get_count(&count) < 0 ||
	    syscon_scratchpad_read(SYSCON_SCRATCHPAD_RTC_CARRY, &carry,
				   sizeof(carry)) < 0 ||
	    syscon_rtc_set_count(0) < 0) {
		return -1;
	}

	carry += count;
	for (size_t i = 0; i < sizeof(base); i++)
		base[i] = base_raw >> (8 * i);

	if (syscon_scratchpad_write(SYSCON_SCRATCHPAD_RTC_CARRY, &carry,
				    sizeof(carry)) < 0 ||
	    syscon_scratchpad_write(SYSCON_SCRATCHPAD_RTC_BASE, base,
				    sizeof(base)) < 0) {
		return -1;
	}

	return 0;
}

int syscon_reset_device(int type, int mode)
{
	/*
	 * The first call after a start can hang when the branch predictor is
	 * not cleared before it (measured on a Vita 1000).
	 */
	branch_predictor_invalidate();

	return (int)smc(SMC_RESET_DEVICE, type, mode, 0, 0);
}

void syscon_cold_reset(void)
{
	if (syscon_cmd(SYSCON_CMD_COLD_RESET, nullptr, 0, nullptr, 0) == 0)
		mdelay(SYSCON_COLD_RESET_WAIT_MS);
}

int syscon_set_hdmi_cdc_hpd(bool enable)
{
	const uint8_t param = enable;

	return syscon_cmd(SYSCON_CMD_SET_HDMI_CDC_HPD, &param, sizeof(param),
			  nullptr, 0);
}

/* Turn one of the supplies syscon switches on or off */
static int syscon_set_power(uint16_t cmd, bool enable)
{
	const uint8_t param = enable;

	return syscon_cmd(cmd, &param, sizeof(param), nullptr, 0);
}

int syscon_msif_set_power(bool enable)
{
	return syscon_set_power(SYSCON_CMD_MSIF_SET_POWER, enable);
}

int syscon_gc_set_power(bool enable)
{
	return syscon_set_power(SYSCON_CMD_GC_SET_POWER, enable);
}

int syscon_wlan_bt_set_power(bool enable)
{
	return syscon_set_power(SYSCON_CMD_WLAN_BT_SET_POWER, enable);
}

int syscon_motion_set_power(bool enable)
{
	return syscon_set_power(SYSCON_CMD_MOTION_SET_POWER, enable);
}

int syscon_acc_usb_set_power(bool enable)
{
	return syscon_set_power(SYSCON_CMD_ACC_USB_SET_POWER, enable);
}

int syscon_multi_cn_usb_set_power(bool enable)
{
	return syscon_set_power(SYSCON_CMD_MULTI_CN_USB_SET_POWER, enable);
}

int syscon_dolce_ethernet_set_power(bool enable)
{
	return syscon_set_power(SYSCON_CMD_DOLCE_ETHERNET_SET_POWER, enable);
}

int syscon_dolce_usb_a_set_power(bool enable)
{
	return syscon_set_power(SYSCON_CMD_DOLCE_USB_A_SET_POWER, enable);
}

int syscon_ctrl_device_reset(uint8_t device, uint8_t state)
{
	const uint8_t params[2] = { state, device };

	return syscon_cmd(SYSCON_CMD_CTRL_DEVICE_RESET, params, sizeof(params),
			  nullptr, 0);
}

int syscon_get_power_status(uint32_t *power_status, uint8_t *status)
{
	uint32_t value;

	if (syscon_cmd_status(SYSCON_CMD_GET_POWER_STATUS, nullptr, 0, &value,
			      sizeof(value), status) < 0) {
		return -1;
	}
	if (power_status)
		*power_status = value;

	return 0;
}

static int syscon_read_u16(uint16_t cmd, uint16_t *value)
{
	return syscon_cmd(cmd, nullptr, 0, value, sizeof(*value));
}

int syscon_get_battery(struct syscon_battery *battery)
{
	const bool new = g_baryon_version >= SYSCON_BATTERY_NEW_VERSION;
	uint32_t power_status;
	uint16_t percent, current, temperature;
	uint8_t status;
	int ret = 0;

	memset(battery, 0, sizeof(*battery));

	if (syscon_get_power_status(&power_status, &status) < 0)
		return -1;

	/* Boards without a charger, like the PSTV, report a full battery */
	battery->present = (power_status & SYSCON_POWER_STATUS_BATTERY) &&
			   board_get()->has_battery;
	battery->external_power = status & SYSCON_STATUS_EXTERNAL_POWER;
	/* Only meaningful while external power is connected */
	battery->charging = battery->external_power &&
			    (power_status & SYSCON_POWER_STATUS_CHARGING);
	if (!battery->present)
		return 0;

	ret |= syscon_read_u16(SYSCON_CMD_BATTERY_GET_LIFE_PERCENT, &percent);
	ret |= syscon_read_u16(new ? SYSCON_CMD_BATTERY_GET_REMAIN_CAP
				   : SYSCON_CMD_BATTERY_GET_REMAIN_CAP_OLD,
			       &battery->remain_mah);
	ret |= syscon_read_u16(new ? SYSCON_CMD_BATTERY_GET_FULL_CAP
				   : SYSCON_CMD_BATTERY_GET_FULL_CAP_OLD,
			       &battery->full_mah);
	ret |= syscon_read_u16(new ? SYSCON_CMD_BATTERY_GET_VOLTAGE
				   : SYSCON_CMD_BATTERY_GET_VOLTAGE_OLD,
			       &battery->voltage_mv);
	ret |= syscon_read_u16(new ? SYSCON_CMD_BATTERY_GET_CURRENT
				   : SYSCON_CMD_BATTERY_GET_CURRENT_OLD,
			       &current);
	ret |= syscon_read_u16(new ? SYSCON_CMD_BATTERY_GET_TEMP
				   : SYSCON_CMD_BATTERY_GET_TEMP_OLD,
			       &temperature);

	battery->percent = percent;
	battery->current_ma = (int16_t)current;
	battery->temperature = temperature - SYSCON_BATTERY_TEMP_ZERO;

	return ret ? -1 : 0;
}
