/* SPDX-License-Identifier: MIT */
#ifndef SYSCON_H
#define SYSCON_H

#include <stddef.h>
#include <stdint.h>

#define SYSCON_CMD_GET_BARYON_VERSION	      0x001
#define SYSCON_CMD_GET_HARDWARE_INFO	      0x005
#define SYSCON_CMD_GET_HARDWARE_FLAGS	      0x006
/* 2 bytes, see SYSCON_WAKE_REASON_XXX */
#define SYSCON_CMD_GET_WAKE_REASON	      0x010
#define SYSCON_CMD_RTC_GET_COUNT	      0x011
#define SYSCON_CMD_RTC_GET_ALARM	      0x012
#define SYSCON_CMD_SET_UNK_080		      0x080
#define SYSCON_CMD_RTC_SET_COUNT	      0x081
/* The count from which on the alarm is there, 4 bytes, all ones for none */
#define SYSCON_CMD_RTC_SET_ALARM	      0x082
#define SYSCON_CMD_SCRATCHPAD_READ	      0x090
#define SYSCON_CMD_SCRATCHPAD_WRITE	      0x091
#define SYSCON_CMD_CTRL_READ		      0x101
#define SYSCON_CMD_CTRL_SET_ANALOG_SAMPLING   0x180
/* The low bits select the ports: 0 both, 1 front, 2 back */
#define SYSCON_CMD_TOUCH_READ		      0x300
#define SYSCON_CMD_TOUCH_GET_DEVICE_INFO      0x380
#define SYSCON_CMD_TOUCH_CONFIGURE	      0x381
#define SYSCON_CMD_TOUCH_SET_FORCE_LEVEL      0x387
#define SYSCON_CMD_TOUCH_GET_DEVICE_INFO_EXT  0x390
#define SYSCON_CMD_TOUCH_GET_FRONT_FW_VERSION 0x3A7
#define SYSCON_CMD_TOUCH_GET_BACK_FW_VERSION  0x3B7
#define SYSCON_CMD_GET_POWER_STATUS	      0x800
/* Battery reads of syscon versions before SYSCON_BATTERY_NEW_VERSION */
#define SYSCON_CMD_BATTERY_GET_REMAIN_CAP_OLD 0x802
#define SYSCON_CMD_BATTERY_GET_VOLTAGE_OLD    0x803
#define SYSCON_CMD_BATTERY_GET_TEMP_OLD	      0x8A0
#define SYSCON_CMD_BATTERY_GET_FULL_CAP_OLD   0x8A1
#define SYSCON_CMD_BATTERY_GET_CURRENT_OLD    0x8A2
#define SYSCON_CMD_BATTERY_GET_REMAIN_CAP     0x900
#define SYSCON_CMD_BATTERY_GET_VOLTAGE	      0x901
#define SYSCON_CMD_BATTERY_GET_LIFE_PERCENT   0x902
#define SYSCON_CMD_BATTERY_GET_TEMP	      0x981
#define SYSCON_CMD_BATTERY_GET_FULL_CAP	      0x982
#define SYSCON_CMD_BATTERY_GET_CURRENT	      0x983
#define SYSCON_CMD_BATTERY_GET_HEALTH	      0x985 /* Bits 7:0 in percent */
#define SYSCON_CMD_BATTERY_GET_FULL_CAP_NOW   0x98A /* mAh, falls with age */
#define SYSCON_CMD_BATTERY_GET_GAUGE_TEMP     0x98B /* 0.1 K, the gauge chip */
#define SYSCON_CMD_BATTERY_GET_CYCLE_COUNT    0x98C
#define SYSCON_CMD_COLD_RESET		      0x801
#define SYSCON_CMD_SET_HDMI_CDC_HPD	      0x886
#define SYSCON_CMD_MOTION_SET_POWER	      0x887
#define SYSCON_CMD_GC_SET_POWER		      0x888
#define SYSCON_CMD_ACC_USB_SET_POWER	      0x889
#define SYSCON_CMD_WLAN_BT_SET_POWER	      0x88A
#define SYSCON_CMD_CTRL_DEVICE_RESET	      0x88F
#define SYSCON_CMD_MSIF_SET_POWER	      0x89B
#define SYSCON_CMD_MULTI_CN_USB_SET_POWER     0x89C
#define SYSCON_CMD_DOLCE_ETHERNET_SET_POWER   0x8C5
#define SYSCON_CMD_DOLCE_USB_A_SET_POWER      0x8C9

/* Devices for syscon_ctrl_device_reset() */
#define SYSCON_DEVICE_MOTION  0x02
#define SYSCON_DEVICE_TOUCH   0x0C
#define SYSCON_DEVICE_WLAN_BT 0x10

/* Model field of the hardware info, also in the boot loader parameters */
#define SYSCON_HARDWARE_INFO_MODEL_MASK	       0xFF0000
#define SYSCON_HARDWARE_INFO_MODEL_VITA2K      0x800000
/* Later Vita 2000 boards */
#define SYSCON_HARDWARE_INFO_MODEL_VITA2K_LATE 0x820000

#define SYSCON_HARDWARE_FLAGS_SIZE 16

/* Bits of the status byte that starts every reply */
#define SYSCON_STATUS_EXTERNAL_POWER (1 << 3)

/* Bits of the power status */
#define SYSCON_POWER_STATUS_CHARGING (1 << 1)
#define SYSCON_POWER_STATUS_AC	     (1 << 5)
#define SYSCON_POWER_STATUS_BATTERY  (1 << 6)

/* From this syscon version on, the battery reads are the 0x9xx commands */
#define SYSCON_BATTERY_NEW_VERSION 0x70504

#define SYSCON_SCRATCHPAD_SIZE	       256
#define SYSCON_SCRATCHPAD_MAX_TRANSFER 24

/*
 * The real time clock: syscon counts half seconds, and the scratchpad keeps
 * the time the counter started from, in microseconds since 0001-01-01 00:00
 * UTC shifted right by 19 bits.
 */
#define SYSCON_RTC_COUNT_US		500000
/* Half seconds the counter ran before it was last restarted, 32 bits */
#define SYSCON_SCRATCHPAD_RTC_CARRY	0x08
/* Physical address of what a resume needs, for a suspend and a soft reset */
#define SYSCON_SCRATCHPAD_RESUME	0x0C
#define SYSCON_SCRATCHPAD_RTC_BASE	0x10
#define SYSCON_SCRATCHPAD_RTC_BASE_SIZE 5
#define SYSCON_RTC_BASE_SHIFT		19
/* Microseconds from 0001-01-01 to 1970-01-01 */
#define SYSCON_RTC_UNIX_EPOCH_US	62135596800000000ULL

#define SYSCON_RESET_TYPE_POWEROFF   0
#define SYSCON_RESET_TYPE_SUSPEND    1
#define SYSCON_RESET_TYPE_COLD_RESET 2
#define SYSCON_RESET_TYPE_SOFT_RESET 17

/*
 * Mode of a suspend: bit n lets source n wake the device, the reason for the
 * start has the same number. The power button always does. A USB cable that is
 * already in wakes it at once, and so does the WLAN and Bluetooth chip while its
 * supply is off. The secure world refuses bits 5 and 10.
 */
#define SYSCON_RESET_MODE_WAKE_ALARM   (1 << 1)
#define SYSCON_RESET_MODE_WAKE_WLAN_BT (1 << 2)
#define SYSCON_RESET_MODE_WAKE_USB     (1 << 15)

/* Why the device started */
#define SYSCON_WAKE_REASON_RESUME  (1 << 7) /* From a suspend or soft reset */
#define SYSCON_WAKE_REASON_MASK	   0x7F
#define SYSCON_WAKE_REASON_BUTTON  0x00
#define SYSCON_WAKE_REASON_ALARM   0x01
#define SYSCON_WAKE_REASON_WLAN_BT 0x02
#define SYSCON_WAKE_REASON_SOFT_RESET 0x0A
#define SYSCON_WAKE_REASON_USB	      0x0F

struct syscon_battery {
	bool present;
	bool charging;
	bool external_power; /* A charger or USB power is connected */
	uint8_t percent;
	uint16_t remain_mah;
	uint16_t full_mah;
	uint16_t voltage_mv;
	int16_t current_ma;
	int16_t temperature; /* Tenths of a degree Celsius */
};

/* A clock time as a UTC date */
struct syscon_rtc_date {
	uint16_t year;
	uint8_t month; /* 1 to 12 */
	uint8_t day;   /* 1 to 31 */
	uint8_t hour;
	uint8_t minute;
	uint8_t second;
};

/* A Vita 2000 board, an early or a later one */
static inline bool syscon_hardware_info_is_vita2k(uint32_t hardware_info)
{
	const uint32_t model = hardware_info & SYSCON_HARDWARE_INFO_MODEL_MASK;

	return model == SYSCON_HARDWARE_INFO_MODEL_VITA2K ||
	       model == SYSCON_HARDWARE_INFO_MODEL_VITA2K_LATE;
}

[[nodiscard]] int syscon_init(void);
/*
 * Returns 0, or -1 when syscon does not answer or the command fails. The reply
 * is zero filled past the data syscon sent, and all zero on failure.
 */
[[nodiscard]] int syscon_cmd(uint16_t cmd, const void *params,
			     size_t params_size, void *reply,
			     size_t reply_size);
[[nodiscard]] int syscon_scratchpad_read(uint16_t offset, void *buffer,
					 size_t size);
[[nodiscard]] int syscon_scratchpad_write(uint16_t offset, const void *buffer,
					  size_t size);
uint32_t syscon_get_baryon_version(void);
uint32_t syscon_get_hardware_info(void);
const uint8_t *syscon_get_hardware_flags(void);
[[nodiscard]] int syscon_rtc_get_count(uint32_t *count);
/*
 * Read the clock in microseconds since 0001-01-01 00:00 UTC. Returns -1 when
 * syscon does not answer or the base was never set.
 */
[[nodiscard]] int syscon_rtc_get_time(uint64_t *time_us);
[[nodiscard]] int syscon_rtc_set_count(uint32_t count);

/* Split a time in microseconds since 0001-01-01 00:00 UTC into its date */
void syscon_rtc_to_date(uint64_t time_us, struct syscon_rtc_date *date);
/*
 * Set the clock, in microseconds since 0001-01-01 00:00 UTC: restart the
 * counter, add what it had counted to the carry, and keep the time as the new
 * base. The base holds 2^19 us steps, so the time is cut to about 0.5 s.
 */
[[nodiscard]] int syscon_rtc_set_time(uint64_t time_us);
/*
 * Reset, suspend or turn off with SYSCON_RESET_TYPE_XXX and
 * SYSCON_RESET_MODE_XXX. It only returns when the secure world refuses the
 * type or the mode, with a value that is not 0. The DRAM keeps its data in a
 * suspend and a soft reset. After a suspend the SoC starts like after a boot,
 * and the codec, the motion sensor and the analog sampling of the sticks have
 * to be set up again.
 */
int syscon_reset_device(int type, int mode);
/*
 * Reset the whole device with the syscon command. It only returns when that
 * fails, because syscon does not answer or the device keeps running.
 */
void syscon_cold_reset(void);
/* These return 0, or -1 when syscon does not answer or refuses */
[[nodiscard]] int syscon_set_hdmi_cdc_hpd(bool enable);
[[nodiscard]] int syscon_ctrl_device_reset(uint8_t device, uint8_t state);
/* The supplies: 0, or -1 when syscon does not answer or refuses */
[[nodiscard]] int syscon_msif_set_power(bool enable);
/*
 * The game card slot supply. It stays off for 1.15 s after a power off, a power
 * on sent sooner waits for the rest of that time.
 */
[[nodiscard]] int syscon_gc_set_power(bool enable);
[[nodiscard]] int syscon_wlan_bt_set_power(bool enable);
[[nodiscard]] int syscon_motion_set_power(bool enable);
/*
 * VBUS of the USB ports when they work as a host: the accessory port of the
 * handhelds on bus 0 and the multi connector on bus 2. The PSTV has its USB-A
 * port on bus 0 and its Ethernet adapter on bus 2, each with a supply of its
 * own. Both are on when the PSTV starts, and stay off for a while after a power
 * off: 1 s for the USB-A port and 0.15 s for the Ethernet adapter. See
 * usb_phy.h and ehci.h.
 */
[[nodiscard]] int syscon_acc_usb_set_power(bool enable);
[[nodiscard]] int syscon_multi_cn_usb_set_power(bool enable);
[[nodiscard]] int syscon_dolce_ethernet_set_power(bool enable);
[[nodiscard]] int syscon_dolce_usb_a_set_power(bool enable);

/*
 * Read the power status (SYSCON_POWER_STATUS_*) and the reply status
 * (SYSCON_STATUS_*). Either pointer can be null.
 */
[[nodiscard]] int syscon_get_power_status(uint32_t *power_status,
					  uint8_t *status);
/*
 * Read the battery state. Without a battery, as on the PSTV, only present,
 * charging and external_power are filled in and the rest stays zero.
 */
[[nodiscard]] int syscon_get_battery(struct syscon_battery *battery);

#endif
