/* SPDX-License-Identifier: MIT */
#include "board.h"
#include "bd65b60.h"
#include "clockgen.h"
#include "syscon.h"
#include "sysroot.h"
#include "timer.h"
#include "utils.h"

/* I2C speeds: models before the Vita 2000 and from it on */
#define BOARD_I2C_SPEED_EARLY 5
#define BOARD_I2C_SPEED_LATE  4

/* Memory card interface config on SoC revision 0 */
#define BOARD_MSIF_REV0_HANDHELD 0x300
#define BOARD_MSIF_REV0_DOLCE	 0
/* And on SoC revision 1, before the Vita 2000 and from it on */
#define BOARD_MSIF_REV1_EARLY	 0x35000C
#define BOARD_MSIF_REV1_LATE	 0x7000A

/* The WLAN/BT chip wants its clock this long before its power */
#define BOARD_WLAN_BT_CLOCK_MS 5
/* And to be held in reset this long, and as long again after it */
#define BOARD_WLAN_BT_RESET_MS 10

/* The USB port of the handhelds goes to this bus */
#define BOARD_USB_MULTI_CONNECTOR_BUS 2
/* GPIO0, the pins of that port. The reset line is only on the first kind */
#define BOARD_USB_POWER_PORT	      5
#define BOARD_USB_HOST_PORT	      12
#define BOARD_USB_BUS_RESET_PORT      24
/* GPIO1, high, the multi connector data lines go to the PHY */
#define BOARD_USB_SWITCH_PORT	      3

/*
 * PHY settings the Vita 2000 boards need as a device. A host needs 0 in both,
 * so nothing of device mode stays.
 */
#define BOARD_USB_VITA2K_DEVICE_CONFIG0 0x80C47064
#define BOARD_USB_VITA2K_DEVICE_CONFIG1 0x18

/* The model and the board revision under it */
#define BOARD_HARDWARE_INFO_BOARD_MASK 0xFFFF00

#define BOARD_BACKLIGHT(list) \
	((struct lcd_backlight_info){ (list), ARRAY_SIZE(list) })

/* Bits 4 and 6 are not in the datasheet, every board sets them */
#define BOARD_BACKLIGHT_CONTROL                                           \
	(BD65B60_CONTROL_PWM | BD65B60_CONTROL_SHORT_PROTECT | (1 << 4) | \
	 (1 << 6))

/*
 * The boards with a Conexant audio codec. The datasheet has registers 0x04 and
 * 0x06 as unused, so these boards may have a variant of the chip.
 */
static const struct lcd_backlight_cmd board_backlight_conexant[] = {
	{ BD65B60_REG_COMMON1,
	  BD65B60_COMMON1_OVP_31V | BD65B60_COMMON1_OCP_1A },
	{ BD65B60_REG_LED_SELECT, BD65B60_LED_SELECT_LED1 },
	{ 0x04, 0x00 },
	{ BD65B60_REG_CURRENT, 0xFF },
	{ 0x06, 0x06 },
	{ BD65B60_REG_CONTROL, BOARD_BACKLIGHT_CONTROL },
};

static const struct lcd_backlight_cmd board_backlight_early[] = {
	{ BD65B60_REG_COMMON1,
	  BD65B60_COMMON1_OVP_31V | BD65B60_COMMON1_OCP_1A },
	{ BD65B60_REG_LED_SELECT,
	  BD65B60_LED_SELECT_LED1 | BD65B60_LED_SELECT_LED2 },
	{ BD65B60_REG_CURRENT, 0xFF },
	{ BD65B60_REG_CONTROL, BOARD_BACKLIGHT_CONTROL },
};

static const struct lcd_backlight_cmd board_backlight_mid[] = {
	{ BD65B60_REG_COMMON1,
	  BD65B60_COMMON1_OVP_31V | BD65B60_COMMON1_OCP_1A },
	{ BD65B60_REG_LED_SELECT, BD65B60_LED_SELECT_LED1 },
	{ BD65B60_REG_CURRENT, 0xFF },
	{ BD65B60_REG_CONTROL, BOARD_BACKLIGHT_CONTROL },
};

static const struct lcd_backlight_cmd board_backlight_late[] = {
	{ BD65B60_REG_COMMON1,
	  BD65B60_COMMON1_OVP_23V5 | BD65B60_COMMON1_OCP_1A },
	{ BD65B60_REG_LED_SELECT,
	  BD65B60_LED_SELECT_LED1 | BD65B60_LED_SELECT_LED2 },
	{ BD65B60_REG_CURRENT, 0xFF },
	{ BD65B60_REG_CONTROL, BOARD_BACKLIGHT_CONTROL },
};

/*
 * How the board wires the USB port of a handheld, the multi connector or the
 * micro USB port depending on the model. Both kinds have a power pin and a
 * host pin, the first one also a bus reset line. The PSTV has no such port.
 */
enum board_multi_connector {
	BOARD_MULTI_CONNECTOR_NONE,
	BOARD_MULTI_CONNECTOR_KIND1,
	BOARD_MULTI_CONNECTOR_KIND2,
};

/* Which multi connector wiring a board has, from the hardware info */
static const struct {
	uint32_t mask;
	uint32_t value;
	enum board_multi_connector kind;
} board_multi_connectors[] = {
	{ 0xDF0000, 0x400000, BOARD_MULTI_CONNECTOR_KIND1 },
	{ 0xFF0000, 0x300000, BOARD_MULTI_CONNECTOR_KIND1 },
	/* The Vita 2000 boards, see syscon_hardware_info_is_vita2k() */
	{ 0xFD0000, 0x800000, BOARD_MULTI_CONNECTOR_KIND2 },
	{ 0xFF0000, 0x900000, BOARD_MULTI_CONNECTOR_KIND2 },
};

static struct board board;

static enum display_type board_display(void)
{
	if (sysroot_model_is_dolce())
		return DISPLAY_TYPE_HDMI;

	return sysroot_panel_is_lcd() ? DISPLAY_TYPE_LCD : DISPLAY_TYPE_OLED;
}

/* There is no driver for the codec of the boards with a Conexant one */
static enum audio_type board_audio(void)
{
	if (sysroot_model_is_dolce())
		return AUDIO_TYPE_HDMI;

	return sysroot_is_au_codec_ic_conexant() ? AUDIO_TYPE_NONE
						 : AUDIO_TYPE_WM8962;
}

/* The late Vita 2000 boards have the sensor itself on the SPI bus */
static enum motion_sensor board_motion_sensor(void)
{
	const uint32_t model =
		sysroot_get_hardware_info() & SYSCON_HARDWARE_INFO_MODEL_MASK;

	return model == SYSCON_HARDWARE_INFO_MODEL_VITA2K_LATE
		       ? MOTION_SENSOR_ICM20608
		       : MOTION_SENSOR_MCU;
}

/*
 * Compared as one number of the model and the board revision under it. Only the
 * exact revision 0x804000 is out of order.
 */
static struct lcd_backlight_info board_lcd_backlight(void)
{
	const uint32_t rev =
		sysroot_get_hardware_info() & BOARD_HARDWARE_INFO_BOARD_MASK;

	if (sysroot_is_au_codec_ic_conexant())
		return BOARD_BACKLIGHT(board_backlight_conexant);
	if (rev != 0x804000 && rev <= 0x8043FF)
		return BOARD_BACKLIGHT(board_backlight_early);
	if (rev < 0x901000)
		return BOARD_BACKLIGHT(board_backlight_mid);
	return BOARD_BACKLIGHT(board_backlight_late);
}

/*
 * The WLAN/BT chip has its own supply and reset line on syscon, and its
 * reference clock on the clock generator. It is powered off first, so that
 * it starts from reset even when it was left on.
 */
static int board_wlan_bt_set_power(bool enable)
{
	int ret = 0;

	/* Do every step of the power off, also when one of them fails */
	if (syscon_ctrl_device_reset(SYSCON_DEVICE_WLAN_BT, 0) < 0)
		ret = -1;
	if (syscon_wlan_bt_set_power(false) < 0)
		ret = -1;
	clockgen_init();
	if (clockgen_set_wlan_bt_clock(enable) < 0)
		ret = -1;
	if (!enable || ret < 0)
		return ret;

	mdelay(BOARD_WLAN_BT_CLOCK_MS);
	if (syscon_wlan_bt_set_power(true) < 0)
		return -1;
	mdelay(BOARD_WLAN_BT_RESET_MS);
	if (syscon_ctrl_device_reset(SYSCON_DEVICE_WLAN_BT, 1) < 0)
		return -1;
	mdelay(BOARD_WLAN_BT_RESET_MS);

	return 0;
}

static enum board_multi_connector board_multi_connector(void)
{
	const uint32_t info = sysroot_get_hardware_info();

	for (size_t i = 0; i < ARRAY_SIZE(board_multi_connectors); i++) {
		if ((info & board_multi_connectors[i].mask) ==
		    board_multi_connectors[i].value) {
			return board_multi_connectors[i].kind;
		}
	}

	return BOARD_MULTI_CONNECTOR_NONE;
}

static void board_describe_usb(struct usb_phy_info *phys)
{
	struct usb_phy_info *multi = &phys[BOARD_USB_MULTI_CONNECTOR_BUS];
	const enum board_multi_connector kind = board_multi_connector();

	phys[1].has_device_port = true;
	/* The PSTV has its Ethernet adapter on this bus */
	multi->has_device_port = !sysroot_model_is_dolce();

	if (kind != BOARD_MULTI_CONNECTOR_NONE) {
		multi->has_detect = true;
		multi->detect_gpio_bus = GPIO_BUS_0;
		multi->power_gpio_port = BOARD_USB_POWER_PORT;
		multi->host_gpio_port = BOARD_USB_HOST_PORT;
		multi->has_switch = true;
		multi->switch_gpio_bus = GPIO_BUS_1;
		multi->switch_gpio_port = BOARD_USB_SWITCH_PORT;
	}

	if (kind == BOARD_MULTI_CONNECTOR_KIND1) {
		multi->has_bus_reset = true;
		multi->bus_reset_gpio_bus = GPIO_BUS_0;
		multi->bus_reset_gpio_port = BOARD_USB_BUS_RESET_PORT;
	}

	if (sysroot_model_is_vita2k()) {
		multi->has_tuning = true;
		multi->tuning[USB_PHY_MODE_DEVICE][0] =
			BOARD_USB_VITA2K_DEVICE_CONFIG0;
		multi->tuning[USB_PHY_MODE_DEVICE][1] =
			BOARD_USB_VITA2K_DEVICE_CONFIG1;
	}
}

void board_init(const struct kbl_param *kbl_param)
{
	sysroot_init(kbl_param);

	const bool dolce = sysroot_model_is_dolce();
	const bool vita2k_or_later = sysroot_model_is_vita2k_or_later();

	board = (struct board){
		.display = board_display(),
		.audio = board_audio(),
		.has_battery = !dolce,
		.i2c_speed = vita2k_or_later ? BOARD_I2C_SPEED_LATE
					     : BOARD_I2C_SPEED_EARLY,
		.motion = board_motion_sensor(),
		.msif = {
			.soc_rev0 = dolce ? BOARD_MSIF_REV0_DOLCE
					  : BOARD_MSIF_REV0_HANDHELD,
			.soc_rev1 = vita2k_or_later ? BOARD_MSIF_REV1_LATE
						    : BOARD_MSIF_REV1_EARLY,
		},
		.sdif = {
			[SDIF_HOST_EMMC] = {
				.voltages = MMC_VDD_165_195,
				.cards = SDIF_SLOT_MMC,
				.non_removable = true,
				.bus_width = 8,
				.config_rev0 = 0x200,
				.mode_rev1 = vita2k_or_later ? 5 : 4,
			},
			[SDIF_HOST_GC] = {
				.voltages = MMC_VDD_32_33 | MMC_VDD_33_34,
				/*
				 * Game cards are MMC, and an adapter can hold
				 * an SD card
				 */
				.cards = SDIF_SLOT_MMC | SDIF_SLOT_SD,
				.bus_width = 4,
				.set_power = syscon_gc_set_power,
				.config_rev0 = dolce ? 0 : 0x200,
				.mode_rev1 = vita2k_or_later ? 3 : 2,
				.sd_mode_rev1 = vita2k_or_later ? 6 : 0,
			},
			[SDIF_HOST_WLAN_BT] = {
				.voltages = MMC_VDD_165_195,
				.cards = SDIF_SLOT_SDIO,
				.bus_width = 4,
				.set_power = board_wlan_bt_set_power,
				.config_rev0 = dolce ? 0 : SDIF_NO_SETTING,
				.mode_rev1 = vita2k_or_later ? 3 : 2,
			},
			[SDIF_HOST_MICRO_SD] = {
				.voltages = MMC_VDD_32_33 | MMC_VDD_33_34,
				.cards = SDIF_SLOT_SD,
				/* A microSD card has 4 data lines */
				.bus_width = 4,
				.config_rev0 = dolce ? 0 : SDIF_NO_SETTING,
				.mode_rev1 = SDIF_NO_SETTING,
			},
		},
		.lcd_backlight = board_lcd_backlight(),
	};
	board_describe_usb(board.usb_phy);
}

const struct board *board_get(void)
{
	return &board;
}
