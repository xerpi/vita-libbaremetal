/* SPDX-License-Identifier: MIT */
#include "clockgen.h"
#include "i2c.h"
#include "pervasive.h"
#include "utils.h"

#define CLOCKGEN_I2C_BUS  I2C_BUS_0
#define CLOCKGEN_I2C_ADDR 0xD2

/* The registers start at 0x80, one byte each */
#define CLOCKGEN_REG_ID	    0x80 /* Bits 7:4 the revision, 3:0 the vendor */
#define CLOCKGEN_REG_ENABLE 0x81 /* One bit per clock output */

/* The part that gates the WLAN/BT clock, the others always drive it */
#define CLOCKGEN_ID_WLAN_BT_GATE 0x2F
#define CLOCKGEN_ENABLE_WLAN_BT	 BIT(7)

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
