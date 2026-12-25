/* SPDX-License-Identifier: MIT */
#include "clockgen.h"
#include "i2c.h"
#include "pervasive.h"
#include "utils.h"

#define CLOCKGEN_I2C_BUS  I2C_BUS_0
#define CLOCKGEN_I2C_ADDR 0xD2

/*
 * The chip makes the clocks of the SoC from one crystal: 27 MHz for the pixel
 * clocks, 37 MHz for the CPU and the buses, 48 MHz for USB, SDIF, UART and
 * the timers, 24.576 or 22.5792 MHz for audio. On the PS TV it is an onsemi
 * P1P40167, vendor 0xC. The Vita 1000 has one of vendor 0xF.
 *
 * The registers start at 0x80, one byte each.
 */
#define CLOCKGEN_REG_ID	    0x80
#define CLOCKGEN_REG_ENABLE 0x81
#define CLOCKGEN_REG_SPREAD 0x82

#define CLOCKGEN_ID_REVISION_MASK GENMASK(7, 4)
#define CLOCKGEN_ID_VENDOR_MASK	  GENMASK(3, 0)
/* The part that gates the WLAN/BT clock, the others always drive it */
#define CLOCKGEN_ID_WLAN_BT_GATE  0x2F

#define CLOCKGEN_ENABLE_AUDIO_24M BIT(0) /* 24.576 MHz, else 22.5792 */
/* Clock of the motion sensor from vendor 0xF revision 2 on, else reserved */
#define CLOCKGEN_ENABLE_MOTION	  BIT(1)
#define CLOCKGEN_ENABLE_UNK_2	  BIT(2) /* Reserved, no effect */
#define CLOCKGEN_ENABLE_CAMERA	  BIT(3) /* 22.5792 MHz of the cameras */
#define CLOCKGEN_ENABLE_AUDIO	  BIT(4) /* I2S and S/PDIF */
#define CLOCKGEN_ENABLE_48M	  BIT(5)
#define CLOCKGEN_ENABLE_37M	  BIT(6) /* Never clear it, the SoC stops */
#define CLOCKGEN_ENABLE_27M	  BIT(7)
#define CLOCKGEN_ENABLE_WLAN_BT	  BIT(7) /* On ID 0x2F instead of 27M */

/*
 * How far the 37 MHz goes down and up again, 32000 times a second. The average is
 * half of it lower. All other clocks stay as they are. Values not listed are off.
 */
#define CLOCKGEN_SPREAD_MASK GENMASK(2, 0)
#define CLOCKGEN_SPREAD_OFF  0
#define CLOCKGEN_SPREAD_0_5  1 /* 0.5 %, 36.904 MHz on average */
#define CLOCKGEN_SPREAD_1    2 /* 1 %, 36.816 MHz, the reset value */
#define CLOCKGEN_SPREAD_2    4 /* 2 %, 36.632 MHz */
#define CLOCKGEN_SPREAD_3    6 /* 3 %, 36.456 MHz */

/*
 * PLL settings of the P1P40167. The other vendors have something else here. The
 * values in the comments are the normal ones, with them:
 *
 *   PLL = 27 MHz * N / (2 * P) = 27 * 32 / 6 = 144 MHz
 *   48 MHz = PLL / LAST = 144 / 3
 *   24.576 MHz = PLL * 64 / 375, fixed
 *   22.5792 MHz = PLL * 22M_N / 22M_P / 22M_LAST = 144 * 49 / 125 / 2.5
 *
 * An N has 10 bits and a bit that doubles it. Its upper 3 bits are in the
 * register of the divider after the PLL.
 */
#define CLOCKGEN_REG_PLL_P	   0x83 /* 0x03, P */
#define CLOCKGEN_REG_PLL_N	   0x84 /* 0x21, CLOCKGEN_PLL_N_* */
#define CLOCKGEN_REG_PLL_48M	   0x85 /* 0x30, CLOCKGEN_PLL_LAST_* */
#define CLOCKGEN_REG_PLL_22M_P	   0x86 /* 0x7D, only used at 22.5792 MHz */
#define CLOCKGEN_REG_PLL_22M_N	   0x87 /* 0x62, CLOCKGEN_PLL_N_* */
#define CLOCKGEN_REG_PLL_22M_LAST  0x88 /* 0x28, CLOCKGEN_PLL_LAST_* */
#define CLOCKGEN_REG_UNK_89	   0x89 /* 0x6D, no effect found */
#define CLOCKGEN_REG_PLL_CONTROL   0x8A /* 0xF9 */
#define CLOCKGEN_REG_PLL_37M_INPUT 0x8B /* 0x2A */

#define CLOCKGEN_PLL_N_LOW_MASK GENMASK(7, 1) /* Bits 6:0 of N */
#define CLOCKGEN_PLL_N_DOUBLE	BIT(0)

#define CLOCKGEN_PLL_LAST_DOUBLE      BIT(7)	    /* Only in PLL_48M */
#define CLOCKGEN_PLL_LAST_MASK	      GENMASK(6, 4) /* Divider after the PLL */
#define CLOCKGEN_PLL_LAST_HALF	      BIT(3)	    /* Adds 0.5 to it */
#define CLOCKGEN_PLL_LAST_N_HIGH_MASK GENMASK(2, 0) /* Bits 9:7 of N */

/* Never clear one of these two, the 37 MHz stops and the SoC with it */
#define CLOCKGEN_PLL_CONTROL_37M_MASK  GENMASK(7, 6)
#define CLOCKGEN_PLL_CONTROL_AUDIO     BIT(5) /* PLL of 22/24 MHz on */
#define CLOCKGEN_PLL_CONTROL_48M       BIT(4) /* PLL of the 48 MHz on */
/* A 1 in either makes the spread 7 to 8 % wider with the same average */
#define CLOCKGEN_PLL_CONTROL_LOOP_MASK GENMASK(2, 1)

/*
 * 1: the 37 MHz are made from the 48 MHz. With 0 they are only while the spread
 * is on, and from the crystal otherwise. No effect is known for the other bits.
 */
#define CLOCKGEN_PLL_37M_INPUT_48M BIT(2)

void clockgen_init(void)
{
	pervasive_i2c_clock_enable(CLOCKGEN_I2C_BUS);
	pervasive_i2c_reset_disable(CLOCKGEN_I2C_BUS);
	i2c_init_bus(CLOCKGEN_I2C_BUS);
}

static int clockgen_read(uint8_t reg, uint8_t *value)
{
	return i2c_transfer_write_read(CLOCKGEN_I2C_BUS, CLOCKGEN_I2C_ADDR,
				       &reg, sizeof(reg), value,
				       sizeof(*value));
}

static int clockgen_write(uint8_t reg, uint8_t value)
{
	const uint8_t buffer[2] = { reg, value };

	return i2c_transfer_write(CLOCKGEN_I2C_BUS, CLOCKGEN_I2C_ADDR, buffer,
				  sizeof(buffer));
}

int clockgen_set_wlan_bt_clock(bool enable)
{
	uint8_t id, enables;

	if (clockgen_read(CLOCKGEN_REG_ID, &id))
		return -1;
	if (id != CLOCKGEN_ID_WLAN_BT_GATE)
		return 0;
	if (clockgen_read(CLOCKGEN_REG_ENABLE, &enables))
		return -1;

	const uint8_t value = enable ? enables | CLOCKGEN_ENABLE_WLAN_BT
				     : enables & ~CLOCKGEN_ENABLE_WLAN_BT;
	if (value == enables)
		return 0;

	return clockgen_write(CLOCKGEN_REG_ENABLE, value);
}
