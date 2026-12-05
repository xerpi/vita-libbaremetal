#include "syscon.h"
#include "pervasive.h"
#include "spi.h"
#include "gpio.h"
#include "utils.h"
#include "libc.h"

static uint32_t g_baryon_version;
static uint32_t g_hardware_info;
static uint8_t g_hardware_flags[16];

/* Packet layout */
#define SYSCON_TX_HEADER_SIZE 3 /* command (16 bits), length */
#define SYSCON_TX_MAX_SIZE    32
#define SYSCON_RX_HEADER_SIZE 4 /* status (16 bits), length, result */
#define SYSCON_RX_RESULT      3
#define SYSCON_RX_MAX_SIZE    128

#define SYSCON_PARAMS_MAX_SIZE (SYSCON_TX_MAX_SIZE - SYSCON_TX_HEADER_SIZE - 1)
#define SYSCON_REPLY_MAX_SIZE  (SYSCON_RX_MAX_SIZE - SYSCON_RX_HEADER_SIZE)

/* Results that mean syscon could not take the command yet */
#define SYSCON_RESULT_BUSY  0x80
#define SYSCON_RESULT_RETRY 0x81

static void syscon_raw_write(const uint8_t *packet, size_t size)
{
	gpio_port_clear(0, GPIO_PORT_SYSCON_OUT);
	spi_write(0, packet, size);
	gpio_port_set(0, GPIO_PORT_SYSCON_OUT);
}

static void syscon_raw_read(uint8_t *buffer, size_t size)
{
	while (!gpio_query_intr(0, GPIO_PORT_SYSCON_IN))
		;

	gpio_acquire_intr(0, GPIO_PORT_SYSCON_IN);

	spi_read(0, buffer, size);

	gpio_port_clear(0, GPIO_PORT_SYSCON_OUT);
}

int syscon_cmd(uint16_t cmd, const void *params, size_t params_size,
	       void *reply, size_t reply_size)
{
	uint8_t tx[SYSCON_TX_MAX_SIZE];
	uint8_t rx[SYSCON_RX_MAX_SIZE];
	const uint8_t *p = params;
	size_t tx_size = SYSCON_TX_HEADER_SIZE + params_size;
	uint8_t sum, result;
	size_t i;

	if (params_size > SYSCON_PARAMS_MAX_SIZE ||
	    reply_size > SYSCON_REPLY_MAX_SIZE)
		return -1;

	tx[0] = cmd & 0xFF;
	tx[1] = cmd >> 8;
	tx[2] = params_size + 1;
	for (i = 0; i < params_size; i++)
		tx[SYSCON_TX_HEADER_SIZE + i] = p[i];

	sum = 0;
	for (i = 0; i < tx_size; i++)
		sum += tx[i];
	tx[tx_size] = ~sum;

	do {
		syscon_raw_write(tx, tx_size + 1);
		syscon_raw_read(rx, sizeof(rx));
		result = rx[SYSCON_RX_RESULT];
	} while (result == SYSCON_RESULT_BUSY || result == SYSCON_RESULT_RETRY);

	if (reply_size)
		memcpy(reply, &rx[SYSCON_RX_HEADER_SIZE], reply_size);

	return result;
}

int syscon_init(void)
{
	uint8_t config[2] = {};

	spi_init(0);

	gpio_set_port_mode(0, GPIO_PORT_SYSCON_OUT, GPIO_PORT_MODE_OUTPUT);
	gpio_set_port_mode(0, GPIO_PORT_SYSCON_IN, GPIO_PORT_MODE_INPUT);
	gpio_set_intr_mode(0, GPIO_PORT_SYSCON_IN, GPIO_INT_MODE_FALLING_EDGE);

	syscon_cmd(SYSCON_CMD_GET_BARYON_VERSION, nullptr, 0, &g_baryon_version,
		   sizeof(g_baryon_version));

	if (g_baryon_version > 0x1000003)
		config[0] = 0x12;
	else if (g_baryon_version > 0x70501)
		config[0] = 2;
	if (config[0])
		syscon_cmd(SYSCON_CMD_SET_UNK_080, config, sizeof(config),
			   nullptr, 0);

	syscon_cmd(SYSCON_CMD_GET_HARDWARE_INFO, nullptr, 0, &g_hardware_info,
		   sizeof(g_hardware_info));
	syscon_cmd(SYSCON_CMD_GET_HARDWARE_FLAGS, nullptr, 0, g_hardware_flags,
		   sizeof(g_hardware_flags));

	return 0;
}

int syscon_scratchpad_read(uint16_t offset, void *buffer, int size)
{
	uint8_t params[3];

	if ((size - 1 >= 0x18) || ((size + offset) >= 0x101))
		return -1;

	params[0] = offset & 0xFF;
	params[1] = offset >> 8;
	params[2] = size;

	syscon_cmd(SYSCON_CMD_SCRATCHPAD_READ, params, sizeof(params), buffer,
		   size);

	return 0;
}

int syscon_scratchpad_write(uint16_t offset, const void *buffer, int size)
{
	uint8_t params[3 + 0x18];

	if ((size - 1 >= 0x18) || ((size + offset) >= 0x101))
		return -1;

	params[0] = offset & 0xFF;
	params[1] = offset >> 8;
	params[2] = size;
	memcpy(&params[3], buffer, size);

	syscon_cmd(SYSCON_CMD_SCRATCHPAD_WRITE, params, 3 + size, nullptr, 0);

	return 0;
}

int syscon_get_baryon_version(void)
{
	return g_baryon_version;
}

int syscon_get_hardware_info(void)
{
	return g_hardware_info;
}

void syscon_reset_device(int type, int mode)
{
	smc(0x11A, type, mode, 0, 0);
}

void syscon_set_hdmi_cdc_hpd(int enable)
{
	uint8_t param = enable;

	syscon_cmd(SYSCON_CMD_SET_HDMI_CDC_HPD, &param, sizeof(param), nullptr,
		   0);
}

void syscon_msif_set_power(int enable)
{
	uint8_t param = enable;

	syscon_cmd(SYSCON_CMD_MSIF_SET_POWER, &param, sizeof(param), nullptr,
		   0);
}

void syscon_ctrl_device_reset(uint32_t param_1, uint32_t param_2)
{
	uint8_t params[2] = { param_2, param_1 };

	syscon_cmd(SYSCON_CMD_CTRL_DEVICE_RESET, params, sizeof(params),
		   nullptr, 0);
}

void syscon_get_touchpanel_device_info(
	struct syscon_touchpanel_device_info *info)
{
	uint8_t data[sizeof(*info)];

	syscon_cmd(SYSCON_CMD_TOUCH_GET_DEVICE_INFO, nullptr, 0, data,
		   sizeof(data));

	info->front_vendor_id = (data[0] << 8) | data[1];
	info->front_fw_version = (data[2] << 8) | data[3];
	info->back_vendor_id = (data[4] << 8) | data[5];
	info->back_fw_version = (data[6] << 8) | data[7];
}

void syscon_get_touchpanel_device_info_ext(
	struct syscon_touchpanel_device_info_ext *info)
{
	uint8_t data[sizeof(*info)];

	syscon_cmd(SYSCON_CMD_TOUCH_GET_DEVICE_INFO_EXT, nullptr, 0, data,
		   sizeof(data));

	info->front_vendor_id = (data[0] << 8) | data[1];
	info->front_fw_version = (data[2] << 8) | data[3];
	info->front_unk1 = (data[4] << 8) | data[5];
	info->front_unk2 = data[6];
	info->front_unk3 = data[7];
	info->unused1 = (data[9] << 8) | data[8];
	info->back_vendor_id = (data[10] << 8) | data[11];
	info->back_fw_version = (data[12] << 8) | data[13];
	info->back_unk1 = (data[14] << 8) | data[15];
	info->back_unk2 = data[16];
	info->back_unk3 = data[17];
	info->unused2 = (data[19] << 8) | data[18];
}

void syscon_get_touchpanel_unk_info_front(uint16_t *data)
{
	uint8_t buff[2];

	syscon_cmd(SYSCON_CMD_TOUCH_GET_FRONT_UNK, nullptr, 0, buff,
		   sizeof(buff));
	*data = buff[0] | (buff[1] << 8);
}

void syscon_get_touchpanel_unk_info_back(uint16_t *data)
{
	uint8_t buff[2];

	syscon_cmd(SYSCON_CMD_TOUCH_GET_BACK_UNK, nullptr, 0, buff,
		   sizeof(buff));
	*data = buff[0] | (buff[1] << 8);
}

void syscon_touch_set_sampling_cycle(int cycles_front, int cycles_back)
{
	uint8_t params[8] = {};

	if (cycles_front >= 0) {
		params[0] = 1;
		params[1] = cycles_front;
	}
	if (cycles_back >= 0) {
		params[4] = 1;
		params[5] = cycles_back;
	}

	syscon_cmd(SYSCON_CMD_TOUCH_SET_SAMPLING_CYCLE, params, sizeof(params),
		   nullptr, 0);
}
