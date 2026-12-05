#ifndef SYSCON_H
#define SYSCON_H

#include <stddef.h>
#include <stdint.h>

#define SYSCON_CMD_GET_BARYON_VERSION	     0x001
#define SYSCON_CMD_GET_HARDWARE_INFO	     0x005
#define SYSCON_CMD_GET_HARDWARE_FLAGS	     0x006
#define SYSCON_CMD_SET_UNK_080		     0x080
#define SYSCON_CMD_SCRATCHPAD_READ	     0x090
#define SYSCON_CMD_SCRATCHPAD_WRITE	     0x091
#define SYSCON_CMD_CTRL_READ		     0x101
#define SYSCON_CMD_CTRL_SET_ANALOG_SAMPLING  0x180
/* The low bits select the ports: 0 both, 1 front, 2 back */
#define SYSCON_CMD_TOUCH_READ		     0x300
#define SYSCON_CMD_TOUCH_GET_DEVICE_INFO     0x380
#define SYSCON_CMD_TOUCH_CONFIGURE	     0x381
#define SYSCON_CMD_TOUCH_SET_SAMPLING_CYCLE  0x387
#define SYSCON_CMD_TOUCH_GET_DEVICE_INFO_EXT 0x390
#define SYSCON_CMD_TOUCH_GET_FRONT_UNK	     0x3A7
#define SYSCON_CMD_TOUCH_GET_BACK_UNK	     0x3B7
#define SYSCON_CMD_SET_HDMI_CDC_HPD	     0x886
#define SYSCON_CMD_CTRL_DEVICE_RESET	     0x88F
#define SYSCON_CMD_MSIF_SET_POWER	     0x89B

#define SYSCON_RESET_TYPE_POWEROFF   0
#define SYSCON_RESET_TYPE_SUSPEND    1
#define SYSCON_RESET_TYPE_COLD_RESET 2
#define SYSCON_RESET_TYPE_SOFT_RESET 17

struct syscon_touchpanel_device_info {
	uint16_t front_vendor_id;
	uint16_t front_fw_version;
	uint16_t back_vendor_id;
	uint16_t back_fw_version;
};

struct syscon_touchpanel_device_info_ext {
	uint16_t front_vendor_id;
	uint16_t front_fw_version;
	uint16_t front_unk1;
	uint8_t front_unk2;
	uint8_t front_unk3;
	uint16_t unused1;
	uint16_t back_vendor_id;
	uint16_t back_fw_version;
	uint16_t back_unk1;
	uint8_t back_unk2;
	uint8_t back_unk3;
	uint16_t unused2;
};

int syscon_init(void);
int syscon_cmd(uint16_t cmd, const void *params, size_t params_size,
	       void *reply, size_t reply_size);
int syscon_scratchpad_read(uint16_t offset, void *buffer, int size);
int syscon_scratchpad_write(uint16_t offset, const void *buffer, int size);
int syscon_get_baryon_version(void);
int syscon_get_hardware_info(void);
void syscon_reset_device(int type, int mode);
void syscon_set_hdmi_cdc_hpd(int enable);
void syscon_msif_set_power(int enable);
void syscon_ctrl_device_reset(uint32_t param_1, uint32_t param_2);
void syscon_get_touchpanel_device_info(
	struct syscon_touchpanel_device_info *info);
void syscon_get_touchpanel_device_info_ext(
	struct syscon_touchpanel_device_info_ext *info);
void syscon_get_touchpanel_unk_info_front(uint16_t *data);
void syscon_get_touchpanel_unk_info_back(uint16_t *data);
void syscon_touch_set_sampling_cycle(int cycles_front, int cycles_back);

#endif
