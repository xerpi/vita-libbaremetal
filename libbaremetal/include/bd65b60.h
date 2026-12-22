/* SPDX-License-Identifier: MIT */
#ifndef BD65B60_H
#define BD65B60_H

/*
 * ROHM BD65B60 white LED driver, a boost converter with two LED strings. The
 * names are from its datasheet, TSZ02201-0G3G0C210420-1-2. The backlight
 * controller of the LCD boards has this address and these registers. The chip
 * has no ID to read, so this is a match by its registers only.
 */
#define BD65B60_I2C_ADDR 0xC8 /* 8 bit, 0x64 as a 7 bit address */

#define BD65B60_REG_COMMON1    0x01
#define BD65B60_REG_LED_SELECT 0x03
#define BD65B60_REG_CURRENT    0x05 /* (n + 1) / 256 of the maximum */
#define BD65B60_REG_CONTROL    0x07
#define BD65B60_REG_ENABLE     0x0E

/* COMMON1: the output voltage and the coil current that trip the protection */
#define BD65B60_COMMON1_OCP_1A	 (1 << 0) /* 1.7 A without it */
#define BD65B60_COMMON1_OVP_23V5 (0 << 3)
#define BD65B60_COMMON1_OVP_28V	 (1 << 3)
#define BD65B60_COMMON1_OVP_31V	 (2 << 3)

/* LED_SELECT: the strings in use, taken when the chip is enabled */
#define BD65B60_LED_SELECT_LED1 (1 << 0)
#define BD65B60_LED_SELECT_LED2 (1 << 2)

/* CONTROL */
#define BD65B60_CONTROL_SHORT_PROTECT (1 << 1) /* Shorted LEDs, at 5.4 V */
#define BD65B60_CONTROL_LOW_PASS      (1 << 2) /* Filter the PWM to DC */
#define BD65B60_CONTROL_PWM	      (1 << 5) /* The PWM pin dims as well */

/* ENABLE */
#define BD65B60_ENABLE_ON (1 << 0)

#endif
