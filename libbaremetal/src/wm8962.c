/* SPDX-License-Identifier: MIT */
#include "wm8962.h"
#include "i2c.h"
#include "pervasive.h"
#include "timer.h"

#define WM8962_I2C_BUS	I2C_BUS_0
#define WM8962_I2C_ADDR 0x34

/* The names of the registers and bits are the ones of the Linux wm8962 driver */
#define WM8962_REG_HPOUTL_VOLUME       0x02
#define WM8962_REG_HPOUTR_VOLUME       0x03
#define WM8962_REG_CLOCKING1	       0x04
#define WM8962_REG_ADC_DAC_CONTROL_1   0x05
#define WM8962_REG_ADC_DAC_CONTROL_2   0x06
#define WM8962_REG_AUDIO_INTERFACE_0   0x07
#define WM8962_REG_CLOCKING2	       0x08
#define WM8962_REG_AUDIO_INTERFACE_1   0x09
#define WM8962_REG_SOFTWARE_RESET      0x0F
#define WM8962_REG_PWR_MGMT_1	       0x19
#define WM8962_REG_PWR_MGMT_2	       0x1A
#define WM8962_REG_SPKOUTL_VOLUME      0x28
#define WM8962_REG_SPKOUTR_VOLUME      0x29
#define WM8962_REG_ADDITIONAL_CTRL_4   0x30
#define WM8962_REG_CLASS_D_CONTROL_1   0x31
#define WM8962_REG_CLOCKING_4	       0x38
#define WM8962_REG_ANALOGUE_HP_0       0x45
#define WM8962_REG_WRITE_SEQ_CONTROL1  0x57
#define WM8962_REG_WRITE_SEQ_CONTROL2  0x5A
#define WM8962_REG_WRITE_SEQ_CONTROL3  0x5D
#define WM8962_REG_WRITE_SEQUENCER_279 0x1117

/* In the volume registers of both kinds of outputs */
#define WM8962_VOLUME_UPDATE	 BIT(8) /* Take the values of both channels */
#define WM8962_VOLUME_ZERO_CROSS BIT(7) /* Change it where the sound is 0 */
#define WM8962_VOLUME_MASK	 GENMASK(6, 0) /* 1 dB a step, 121 is 0 dB */
#define WM8962_VOLUME_0_DB	 121

#define WM8962_DAC_MUTE_RAMP BIT(4)
#define WM8962_DAC_MUTE	     BIT(3)

#define WM8962_WL_MASK	GENMASK(3, 2)
#define WM8962_WL_16	0
#define WM8962_FMT_MASK GENMASK(1, 0)
#define WM8962_FMT_I2S	2

#define WM8962_DAC_AUTOMUTE_SAMPLES_MASK GENMASK(9, 8)
#define WM8962_DAC_AUTOMUTE		 BIT(7)

#define WM8962_VMID_SEL_MASK GENMASK(8, 7)
#define WM8962_BIAS_ENA	     BIT(6)

#define WM8962_DACL_ENA	       BIT(8)
#define WM8962_DACR_ENA	       BIT(7)
#define WM8962_HPOUTL_PGA_ENA  BIT(6)
#define WM8962_HPOUTR_PGA_ENA  BIT(5)
#define WM8962_SPKOUTL_PGA_ENA BIT(4)
#define WM8962_SPKOUTR_PGA_ENA BIT(3)

#define WM8962_SPKOUTR_ENA BIT(7)
#define WM8962_SPKOUTL_ENA BIT(6)

/* ANALOGUE_HP_0, the same bits for the left (7:4) and the right side (3:0) */
#define WM8962_HP_ENA	    0x11
#define WM8962_HP_ENA_DLY   0x22
#define WM8962_HP_ENA_OUTP  0x44
#define WM8962_HP_RMV_SHORT 0x88

#define WM8962_WSEQ_AUTOSEQ_ENA BIT(7)
#define WM8962_WSEQ_ENA		BIT(5)
#define WM8962_WSEQ_START	BIT(7)
#define WM8962_WSEQ_BUSY	BIT(0)
/* The programs of the chip that power everything up and down */
#define WM8962_WSEQ_POWER_UP	0x34
#define WM8962_WSEQ_POWER_DOWN	0x12

#define WM8962_CLOCK_MS	       2
#define WM8962_RESET_MS	       5
#define WM8962_WSEQ_TIMEOUT_MS 600
#define WM8962_HP_DELAY_US     500

struct wm8962_reg_value {
	uint16_t reg;
	uint16_t value;
};

/*
 * SYSCLK is the clock pin, 512 * 48 kHz, and the chip watches its temperature. The bits of
 * the first and the last word are not all known.
 */
static const struct wm8962_reg_value wm8962_setup[] = {
	{ WM8962_REG_CLOCKING2, 0x01E4 },
	{ WM8962_REG_CLOCKING_4, 0x010A },
	{ WM8962_REG_CLOCKING1, 0x0092 },
	{ WM8962_REG_ADDITIONAL_CTRL_4, 0xD227 },
	{ WM8962_REG_WRITE_SEQ_CONTROL1, WM8962_WSEQ_ENA },
	{ WM8962_REG_WRITE_SEQUENCER_279, 0x0100 },
};

/* After the power up program */
static const struct wm8962_reg_value wm8962_start[] = {
	{ WM8962_REG_ADC_DAC_CONTROL_1,
	  WM8962_DAC_MUTE_RAMP | WM8962_DAC_MUTE },
	{ WM8962_REG_ADC_DAC_CONTROL_2, 0 },
	{ WM8962_REG_AUDIO_INTERFACE_0,
	  FIELD_PREP(WM8962_WL_MASK, WM8962_WL_16) |
		  FIELD_PREP(WM8962_FMT_MASK, WM8962_FMT_I2S) },
	{ WM8962_REG_AUDIO_INTERFACE_1,
	  FIELD_PREP(WM8962_DAC_AUTOMUTE_SAMPLES_MASK, 3) |
		  WM8962_DAC_AUTOMUTE },
	{ WM8962_REG_WRITE_SEQ_CONTROL1,
	  WM8962_WSEQ_AUTOSEQ_ENA | WM8962_WSEQ_ENA },
	{ WM8962_REG_PWR_MGMT_1,
	  FIELD_PREP(WM8962_VMID_SEL_MASK, 1) | WM8962_BIAS_ENA },
};

/* Registers and values are 16 bits, the high byte first */
static int wm8962_read(uint16_t reg, uint16_t *value)
{
	const uint8_t address[2] = { reg >> 8, reg & 0xFF };
	uint8_t data[2];

	if (i2c_transfer_write_read(WM8962_I2C_BUS, WM8962_I2C_ADDR, address,
				    sizeof(address), data, sizeof(data)) < 0) {
		return -1;
	}
	*value = data[0] << 8 | data[1];
	return 0;
}

static int wm8962_write(uint16_t reg, uint16_t value)
{
	const uint8_t data[4] = { reg >> 8, reg & 0xFF, value >> 8,
				  value & 0xFF };

	return i2c_transfer_write(WM8962_I2C_BUS, WM8962_I2C_ADDR, data,
				  sizeof(data));
}

static int wm8962_write_list(const struct wm8962_reg_value *list, size_t count)
{
	for (size_t i = 0; i < count; i++)
		if (wm8962_write(list[i].reg, list[i].value) < 0)
			return -1;
	return 0;
}

/* Run a program of the write sequencer and wait for its end */
static int wm8962_run_sequence(uint16_t index)
{
	uint16_t busy = WM8962_WSEQ_BUSY;
	int ret = 0;

	if (wm8962_write(WM8962_REG_WRITE_SEQ_CONTROL2,
			 WM8962_WSEQ_START | index) < 0) {
		return -1;
	}
	if (!POLL_UNTIL_MS((ret = wm8962_read(WM8962_REG_WRITE_SEQ_CONTROL3,
					      &busy)) < 0 ||
				   !(busy & WM8962_WSEQ_BUSY),
			   WM8962_WSEQ_TIMEOUT_MS)) {
		return -1;
	}
	return ret;
}

int wm8962_init(void)
{
	pervasive_i2c_clock_enable(WM8962_I2C_BUS);
	pervasive_i2c_reset_disable(WM8962_I2C_BUS);
	i2c_init_bus(WM8962_I2C_BUS);
	pervasive_audio_codec_clock_set_enabled(true);
	mdelay(WM8962_CLOCK_MS);

	if (wm8962_write(WM8962_REG_SOFTWARE_RESET, 0) < 0)
		return -1;
	mdelay(WM8962_RESET_MS);

	if (wm8962_write_list(wm8962_setup, ARRAY_SIZE(wm8962_setup)) < 0 ||
	    wm8962_run_sequence(WM8962_WSEQ_POWER_UP) < 0 ||
	    wm8962_write_list(wm8962_start, ARRAY_SIZE(wm8962_start)) < 0) {
		return -1;
	}

	/* Also what the power up program turned on */
	if (wm8962_set_outputs(0) < 0)
		return -1;
	return wm8962_set_volume(WM8962_OUTPUT_SPEAKERS |
					 WM8962_OUTPUT_HEADPHONES,
				 WM8962_VOLUME_INIT);
}

int wm8962_exit(void)
{
	int ret = wm8962_set_outputs(0);

	if (wm8962_run_sequence(WM8962_WSEQ_POWER_DOWN) < 0)
		ret = -1;
	if (wm8962_write(WM8962_REG_SOFTWARE_RESET, 0) < 0)
		ret = -1;
	pervasive_audio_codec_clock_set_enabled(false);
	return ret;
}

/* The headphone amplifier goes on in steps, so that it does not pop */
static int wm8962_headphones_on(void)
{
	uint16_t value = WM8962_HP_ENA;

	if (wm8962_write(WM8962_REG_ANALOGUE_HP_0, value) < 0)
		return -1;
	udelay(WM8962_HP_DELAY_US);

	static const uint8_t steps[] = {
		WM8962_HP_ENA_DLY,
		WM8962_HP_ENA_OUTP,
		WM8962_HP_RMV_SHORT,
	};

	for (size_t i = 0; i < ARRAY_SIZE(steps); i++) {
		value |= steps[i];
		if (wm8962_write(WM8962_REG_ANALOGUE_HP_0, value) < 0)
			return -1;
	}
	return 0;
}

int wm8962_set_outputs(uint32_t outputs)
{
	const bool speakers = outputs & WM8962_OUTPUT_SPEAKERS;
	const bool headphones = outputs & WM8962_OUTPUT_HEADPHONES;
	uint16_t power = 0;

	if (speakers || headphones)
		power |= WM8962_DACL_ENA | WM8962_DACR_ENA;
	if (speakers)
		power |= WM8962_SPKOUTL_PGA_ENA | WM8962_SPKOUTR_PGA_ENA;
	if (headphones)
		power |= WM8962_HPOUTL_PGA_ENA | WM8962_HPOUTR_PGA_ENA;

	/* Silent while the amplifiers change */
	if (wm8962_write(WM8962_REG_ADC_DAC_CONTROL_1,
			 WM8962_DAC_MUTE_RAMP | WM8962_DAC_MUTE) < 0 ||
	    wm8962_write(WM8962_REG_ANALOGUE_HP_0, 0) < 0 ||
	    wm8962_write(WM8962_REG_PWR_MGMT_2, power) < 0 ||
	    wm8962_write(WM8962_REG_CLASS_D_CONTROL_1,
			 speakers ? WM8962_SPKOUTL_ENA | WM8962_SPKOUTR_ENA
				  : 0) < 0) {
		return -1;
	}
	if (headphones && wm8962_headphones_on() < 0)
		return -1;
	if (!power)
		return 0;
	return wm8962_write(WM8962_REG_ADC_DAC_CONTROL_1, WM8962_DAC_MUTE_RAMP);
}

int wm8962_set_volume(uint32_t outputs, int volume)
{
	volume = min(max(volume, WM8962_VOLUME_MIN), WM8962_VOLUME_MAX);

	const uint16_t value =
		WM8962_VOLUME_ZERO_CROSS |
		FIELD_PREP(WM8962_VOLUME_MASK, WM8962_VOLUME_0_DB + volume);

	if ((outputs & WM8962_OUTPUT_SPEAKERS) &&
	    (wm8962_write(WM8962_REG_SPKOUTL_VOLUME, value) < 0 ||
	     wm8962_write(WM8962_REG_SPKOUTR_VOLUME,
			  value | WM8962_VOLUME_UPDATE) < 0)) {
		return -1;
	}
	if ((outputs & WM8962_OUTPUT_HEADPHONES) &&
	    (wm8962_write(WM8962_REG_HPOUTL_VOLUME, value) < 0 ||
	     wm8962_write(WM8962_REG_HPOUTR_VOLUME,
			  value | WM8962_VOLUME_UPDATE) < 0)) {
		return -1;
	}
	return 0;
}
