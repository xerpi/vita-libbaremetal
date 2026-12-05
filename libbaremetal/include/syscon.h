#ifndef SYSCON_H
#define SYSCON_H

#include <stddef.h>
#include <stdint.h>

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
