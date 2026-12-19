/* SPDX-License-Identifier: MIT */
#include "hdmi.h"
#include "libc.h"
#include "utils.h"
#include "i2c.h"
#include "gpio.h"
#include "pervasive.h"
#include "syscon.h"
#include "timer.h"

#define HDMI_I2C_ADDR 0x7A

/* Configurable addresses */
#define HDMI_I2C_CEC_ADDR    0x7C
#define HDMI_I2C_PACKET_ADDR 0x70
#define HDMI_I2C_EDID_ADDR   0x7E

/* What the TV is told the source is */
#define HDMI_SPD_DEFAULT_VENDOR	 "SCEI"
#define HDMI_SPD_DEFAULT_PRODUCT "PS TV BM"

/* How long to wait for the TV to answer the HDCP handshake */
#define HDMI_BKSV_TIMEOUT_US 1000000

/* How long the HDCP authentication may take once the TV answered */
#define HDMI_HDCP_AUTH_TIMEOUT_US 5000000

/* HDCP handshakes before hdmi_connect() falls back to plain frames */
#define HDMI_HDCP_ATTEMPTS 3

/* How long to wait for the TV to load the TMDS lines and the PLL to lock */
#define HDMI_LINK_TIMEOUT_US 2000000

/*
 * A TV still locking onto the link takes part in the HDCP handshake but
 * fails the link check two seconds later. 700 ms is enough on the TVs
 * tested on hardware, starting right after the PLL locks is not.
 */
#define HDMI_LINK_SETTLE_MS 700

/* How long an EDID read may take, as in the Linux adv7511 driver */
#define HDMI_EDID_TIMEOUT_US 200000

/* ADV7533 Main registers */
#define ADV7533_REG_PACKET_ENABLE0   0x40
#define ADV7533_REG_VIDEO_CFG	     0x17
#define ADV7533_REG_POWER	     0x41
#define ADV7533_REG_STATUS	     0x42
#define ADV7533_REG_DOWN_DITHER	     0x49
#define ADV7533_REG_INFOFRAME_UPDATE 0x4A
#define ADV7533_REG_GC(x)	     (0x4B + (x))
#define ADV7533_REG_AVI_INFOFRAME(x) (0x55 + (x))
#define ADV7533_REG_INT(x)	     (0x96 + (x))
#define ADV7533_REG_PLL_STATUS	     0x9E
#define ADV7533_REG_EDID_I2C_ADDR    0x43
#define ADV7533_REG_PACKET_I2C_ADDR  0x45
#define ADV7533_REG_HDCP_HDMI_CFG    0xAF
#define ADV7533_REG_EDID_SEGMENT     0xC4
#define ADV7533_REG_EDID_CTRL	     0xC9
#define ADV7533_REG_CEC_I2C_ADDR     0xE1
#define ADV7533_REG_BLACK_IMAGE	     0xD5
#define ADV7533_REG_POWER2	     0xD6
#define ADV7533_REG_V1P2	     0xE4

#define ADV7533_PACKET_ENABLE_GC  BIT(7)
#define ADV7533_PACKET_ENABLE_SPD BIT(6)

#define ADV7533_POWER_POWER_DOWN BIT(6)

/* Aspect of the input, picks the VIC of the 480p and 576p modes */
#define ADV7533_VIDEO_CFG_ASPECT_16_9 BIT(1)

/* Frame rates of 30 Hz and less, as in the Linux adv7511 driver */
#define ADV7533_LOW_REFRESH_RATE_MASK  0x0C
#define ADV7533_LOW_REFRESH_RATE_SHIFT 2
#define ADV7533_LOW_REFRESH_RATE_NONE  0
#define ADV7533_LOW_REFRESH_RATE_24HZ  1
#define ADV7533_LOW_REFRESH_RATE_25HZ  2
#define ADV7533_LOW_REFRESH_RATE_30HZ  3

/* A rising edge reads the EDID segment again */
#define ADV7533_EDID_CTRL_REREAD BIT(4)

#define ADV7533_DOWN_DITHER_8BIT 0x00

#define ADV7533_GC_AVMUTE_MASK	0xC0
#define ADV7533_GC_AVMUTE_CLEAR BIT(7)
#define ADV7533_GC_AVMUTE_SET	BIT(6)

#define ADV7533_GC_COLOR_DEPTH_MASK  0x0F
#define ADV7533_GC_COLOR_DEPTH_24BPP 0x04

#define ADV7533_AVI_INFOFRAME1_AR_MASK	      0x1F
#define ADV7533_AVI_INFOFRAME1_AR_16_9_CENTER 0x2A

/* Picture aspect M1:M0 and active format R3:R0, as in CEA-861 */
#define ADV7533_AVI_INFOFRAME1_PICTURE_ASPECT_MASK   0x30
#define ADV7533_AVI_INFOFRAME1_PICTURE_ASPECT_SHIFT  4
#define ADV7533_AVI_INFOFRAME1_ACTIVE_ASPECT_MASK    0x0F
#define ADV7533_AVI_INFOFRAME1_ACTIVE_ASPECT_PICTURE 0x08

#define ADV7533_AVI_INFOFRAME2_Q_MASK  0x0C
#define ADV7533_AVI_INFOFRAME2_Q_SHIFT 2

#define ADV7533_HDMI_CFG_HDCP_ENABLE	  BIT(7)
#define ADV7533_HDMI_CFG_FRAME_ENCRYPTION BIT(4)
#define ADV7533_HDMI_CFG_MODE_HDMI	  BIT(1)

#define ADV7533_V1P2_ENABLE 0xC0

#define ADV7533_BLACK_IMAGE_ENABLE BIT(0)

#define ADV7533_INT0_EDID_READY		BIT(2)
#define ADV7533_INT0_HDCP_AUTHENTICATED BIT(1)

#define ADV7533_INT1_HDCP_ERROR BIT(7)
#define ADV7533_INT1_BKSV	BIT(6)

#define ADV7533_STATUS_HPD	BIT(6)
#define ADV7533_STATUS_RX_SENSE BIT(5)

#define ADV7533_PLL_STATUS_LOCKED BIT(4)

#define ADV7533_REG_POWER2_HPD_SRC_MASK 0xC0
#define ADV7533_REG_POWER2_HPD_SRC_HPD	BIT(6)

/* ADV7533 CEC registers */
#define ADV7533_REG_CEC_HDMI_ENABLE	    0x03
#define ADV7533_REG_CEC_DSI_CLOCK_DIV	    0x16
#define ADV7533_REG_CEC_DSI_LANES	    0x1C
#define ADV7533_REG_CEC_DSI_VIDEO	    0x25
#define ADV7533_REG_CEC_DSI_INTERNAL_TIMING 0x27
#define ADV7533_REG_CEC_DSI_HTOTAL	    0x28
#define ADV7533_REG_CEC_DSI_HSYNC	    0x2A
#define ADV7533_REG_CEC_DSI_HFP		    0x2C
#define ADV7533_REG_CEC_DSI_HBP		    0x2E
#define ADV7533_REG_CEC_DSI_VTOTAL	    0x30
#define ADV7533_REG_CEC_DSI_VSYNC	    0x32
#define ADV7533_REG_CEC_DSI_VFP		    0x34
#define ADV7533_REG_CEC_DSI_VBP		    0x36
#define ADV7533_REG_CEC_TEST_MODE	    0x55

#define ADV7533_CEC_HDMI_ENABLE 0x89

#define ADV7533_CEC_DSI_CLOCK_DIV_SHIFT 3

#define ADV7533_CEC_DSI_LANES_SHIFT 4

/* The DSI stream is interlaced, needed to detect a 1080i stream */
#define ADV7533_CEC_DSI_VIDEO_INTERLACED BIT(7)

#define ADV7533_CEC_DSI_INTERNAL_TIMING_DISABLE 0x0B
#define ADV7533_CEC_DSI_INTERNAL_TIMING_ENABLE	0xCB
#define ADV7533_CEC_DSI_INTERNAL_TIMING_RESET	0x8B

#define ADV7533_CEC_TEST_MODE_ENABLE BIT(7)

/* ADV7533 Packet registers */
#define ADV7533_PACKET_SPD(x) (0x00 + (x))

/* SPD infoframe layout, from CEA-861 */
#define HDMI_INFOFRAME_TYPE_SPD 0x83
#define HDMI_SPD_VERSION	0x01
#define HDMI_SPD_LENGTH		25
#define HDMI_INFOFRAME_HEADER	4 /* Type, version, length and checksum */
#define HDMI_SPD_VENDOR_SIZE	8
#define HDMI_SPD_PRODUCT_SIZE	16
#define HDMI_SPD_VENDOR		(HDMI_INFOFRAME_HEADER)
#define HDMI_SPD_PRODUCT	(HDMI_SPD_VENDOR + HDMI_SPD_VENDOR_SIZE)
#define HDMI_SPD_SOURCE		(HDMI_SPD_PRODUCT + HDMI_SPD_PRODUCT_SIZE)
#define HDMI_INFOFRAME_CHECKSUM 3

struct reg_sequence {
	uint8_t reg;
	uint8_t val;
};

/* clang-format off */
/* Register values, as in the Linux adv7533 driver */
static const struct reg_sequence adv7533_fixed_registers[] = {
	{ 0x16, 0x20 },
	{ 0x9a, 0xe0 },
	{ 0xba, 0x70 },
	{ 0xde, 0x82 },
	{ 0xe4, 0x40 },
	{ 0xe5, 0x80 },
};

static const struct reg_sequence adv7533_cec_fixed_registers[] = {
	{ 0x15, 0xd0 },
	{ 0x17, 0xd0 },
	{ 0x24, 0x20 },
	{ 0x57, 0x11 },
	{ 0x05, 0xc8 },
};
/* clang-format on */

/* For 2, 3 and 4 lanes */
static const uint8_t adv7533_clock_div_by_lanes[] = { 6, 4, 3 };

static void hdmi_i2c_write(uint8_t addr, uint8_t reg, uint8_t data)
{
	uint8_t buffer[2] = { reg, data };

	i2c_transfer_write(I2C_BUS_HDMI, addr, buffer, sizeof(buffer));
}

static uint8_t hdmi_i2c_read(uint8_t addr, uint8_t reg)
{
	uint8_t read_buffer;
	uint8_t write_buffer = reg;

	i2c_transfer_write_read(I2C_BUS_HDMI, addr, &write_buffer,
				sizeof(write_buffer), &read_buffer,
				sizeof(read_buffer));

	return read_buffer;
}

static void hdmi_write(uint8_t reg, uint8_t data)
{
	hdmi_i2c_write(HDMI_I2C_ADDR, reg, data);
}

static uint8_t hdmi_read(uint8_t reg)
{
	return hdmi_i2c_read(HDMI_I2C_ADDR, reg);
}

static void hdmi_set_bit(uint8_t reg, uint8_t bit)
{
	uint8_t val;
	val = hdmi_read(reg);
	val |= bit;
	hdmi_write(reg, val);
}

static void hdmi_clr_bit(uint8_t reg, uint8_t bit)
{
	uint8_t val;
	val = hdmi_read(reg);
	val &= ~bit;
	hdmi_write(reg, val);
}

static void hdmi_update_bits(uint8_t reg, uint8_t mask, uint8_t val)
{
	uint8_t data = hdmi_read(reg);
	data &= ~mask;
	data |= val & mask;
	hdmi_write(reg, data);
}

static void hdmi_cec_write(uint8_t reg, uint8_t data)
{
	hdmi_i2c_write(HDMI_I2C_CEC_ADDR, reg, data);
}

static void hdmi_cec_clr_bit(uint8_t reg, uint8_t bit)
{
	uint8_t val;
	val = hdmi_i2c_read(HDMI_I2C_CEC_ADDR, reg);
	val &= ~bit;
	hdmi_cec_write(reg, val);
}

static void hdmi_cec_update_bits(uint8_t reg, uint8_t mask, uint8_t val)
{
	uint8_t data = hdmi_i2c_read(HDMI_I2C_CEC_ADDR, reg);
	data &= ~mask;
	data |= val & mask;
	hdmi_cec_write(reg, data);
}

static void hdmi_packet_write(uint8_t reg, uint8_t data)
{
	hdmi_i2c_write(HDMI_I2C_PACKET_ADDR, reg, data);
}

int hdmi_init(void)
{
	pervasive_cec_clock_out_set_enabled(true);

	syscon_set_hdmi_cdc_hpd(true);

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_HDMI_BRIDGE,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_port_clear(GPIO_BUS_0, GPIO_PORT_HDMI_BRIDGE);

	hdmi_write(ADV7533_REG_CEC_I2C_ADDR, HDMI_I2C_CEC_ADDR);
	hdmi_write(ADV7533_REG_PACKET_I2C_ADDR, HDMI_I2C_PACKET_ADDR);
	hdmi_write(ADV7533_REG_EDID_I2C_ADDR, HDMI_I2C_EDID_ADDR);

	return 0;
}

int hdmi_get_hpd_state(void)
{
	return !!(hdmi_read(ADV7533_REG_STATUS) & ADV7533_STATUS_HPD);
}

int hdmi_read_edid_block(uint32_t block, uint8_t *buf)
{
	uint8_t segment = block / 2;
	uint8_t offset;
	bool ready;
	int i;

	/* The chip reads a whole segment of two blocks into its EDID map */
	hdmi_write(ADV7533_REG_INT(0), ADV7533_INT0_EDID_READY);
	if (hdmi_read(ADV7533_REG_EDID_SEGMENT) != segment)
		hdmi_write(ADV7533_REG_EDID_SEGMENT, segment);
	else
		hdmi_set_bit(ADV7533_REG_EDID_CTRL, ADV7533_EDID_CTRL_REREAD);

	ready = POLL_UNTIL_US(hdmi_read(ADV7533_REG_INT(0)) &
				      ADV7533_INT0_EDID_READY,
			      HDMI_EDID_TIMEOUT_US);
	hdmi_clr_bit(ADV7533_REG_EDID_CTRL, ADV7533_EDID_CTRL_REREAD);
	if (!ready)
		return -1;

	/* In two parts, as the Linux driver does for smaller I2C controllers */
	for (i = 0; i < 2; i++) {
		offset = (block % 2) * HDMI_EDID_BLOCK_SIZE +
			 i * HDMI_EDID_BLOCK_SIZE / 2;
		if (i2c_transfer_write_read(I2C_BUS_HDMI, HDMI_I2C_EDID_ADDR,
					    &offset, 1,
					    buf + i * HDMI_EDID_BLOCK_SIZE / 2,
					    HDMI_EDID_BLOCK_SIZE / 2))
			return -1;
	}

	return 0;
}

static bool hdmi_hdcp_failed(void)
{
	return hdmi_read(ADV7533_REG_INT(1)) & ADV7533_INT1_HDCP_ERROR;
}

/* Plain frames, and the TV unmuted */
void hdmi_hdcp_stop(void)
{
	hdmi_update_bits(ADV7533_REG_HDCP_HDMI_CFG,
			 ADV7533_HDMI_CFG_HDCP_ENABLE |
				 ADV7533_HDMI_CFG_FRAME_ENCRYPTION,
			 0);
	hdmi_update_bits(ADV7533_REG_GC(0), ADV7533_GC_AVMUTE_MASK,
			 ADV7533_GC_AVMUTE_CLEAR);
}

/* Authenticate the TV, then encrypt the frames */
int hdmi_hdcp_start(void)
{
	/* Stop any earlier handshake and clear the flags it left */
	hdmi_update_bits(ADV7533_REG_HDCP_HDMI_CFG,
			 ADV7533_HDMI_CFG_HDCP_ENABLE |
				 ADV7533_HDMI_CFG_FRAME_ENCRYPTION,
			 0);
	hdmi_write(ADV7533_REG_INT(0), ADV7533_INT0_HDCP_AUTHENTICATED);
	hdmi_write(ADV7533_REG_INT(1),
		   ADV7533_INT1_BKSV | ADV7533_INT1_HDCP_ERROR);

	/* Mute the TV while the link is not encrypted yet */
	hdmi_update_bits(ADV7533_REG_GC(0), ADV7533_GC_AVMUTE_MASK,
			 ADV7533_GC_AVMUTE_SET);

	/* Authenticate first, the frames get encrypted once that passed */
	hdmi_update_bits(ADV7533_REG_HDCP_HDMI_CFG,
			 ADV7533_HDMI_CFG_HDCP_ENABLE |
				 ADV7533_HDMI_CFG_FRAME_ENCRYPTION,
			 ADV7533_HDMI_CFG_HDCP_ENABLE);

	/* Wait for the BKSV flag, a TV in standby never sends it */
	if (!POLL_UNTIL_US(
		    hdmi_read(ADV7533_REG_INT(1)) &
			    (ADV7533_INT1_BKSV | ADV7533_INT1_HDCP_ERROR),
		    HDMI_BKSV_TIMEOUT_US) ||
	    hdmi_hdcp_failed())
		return -1;

	/* Acknowledge it, the interrupt flags are write 1 to clear */
	hdmi_write(ADV7533_REG_INT(1), ADV7533_INT1_BKSV);

	if (!POLL_UNTIL_US((hdmi_read(ADV7533_REG_INT(0)) &
			    ADV7533_INT0_HDCP_AUTHENTICATED) ||
				   hdmi_hdcp_failed(),
			   HDMI_HDCP_AUTH_TIMEOUT_US) ||
	    hdmi_hdcp_failed())
		return -1;

	hdmi_write(ADV7533_REG_INT(0), ADV7533_INT0_HDCP_AUTHENTICATED);

	hdmi_update_bits(ADV7533_REG_GC(0), ADV7533_GC_AVMUTE_MASK,
			 ADV7533_GC_AVMUTE_CLEAR);
	hdmi_set_bit(ADV7533_REG_HDCP_HDMI_CFG,
		     ADV7533_HDMI_CFG_FRAME_ENCRYPTION);

	return 0;
}

/* A 12 bit timing, the high 8 bits first and the low 4 in the top of the next */
static void hdmi_cec_write_timing(uint8_t reg, uint32_t val)
{
	hdmi_cec_write(reg, val >> 4);
	hdmi_cec_write(reg + 1, (val << 4) & 0xFF);
}

void hdmi_set_timing_generator(const struct dsi_timing *timing)
{
	if (!timing) {
		hdmi_cec_write(ADV7533_REG_CEC_DSI_INTERNAL_TIMING,
			       ADV7533_CEC_DSI_INTERNAL_TIMING_DISABLE);
		return;
	}

	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_HTOTAL, timing->htotal);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_HSYNC, timing->hsw);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_HFP, timing->hfp);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_HBP, timing->hbp);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_VTOTAL, timing->vtotal);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_VSYNC, timing->vsw);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_VFP, timing->vfp);
	hdmi_cec_write_timing(ADV7533_REG_CEC_DSI_VBP, timing->vbp);

	/* Restart it with the new timing, as the Linux adv7533 driver does */
	hdmi_cec_write(ADV7533_REG_CEC_DSI_INTERNAL_TIMING,
		       ADV7533_CEC_DSI_INTERNAL_TIMING_ENABLE);
	hdmi_cec_write(ADV7533_REG_CEC_DSI_INTERNAL_TIMING,
		       ADV7533_CEC_DSI_INTERNAL_TIMING_RESET);
	hdmi_cec_write(ADV7533_REG_CEC_DSI_INTERNAL_TIMING,
		       ADV7533_CEC_DSI_INTERNAL_TIMING_ENABLE);
}

void hdmi_set_interlaced_input(bool interlaced)
{
	hdmi_cec_update_bits(ADV7533_REG_CEC_DSI_VIDEO,
			     ADV7533_CEC_DSI_VIDEO_INTERLACED,
			     interlaced ? ADV7533_CEC_DSI_VIDEO_INTERLACED : 0);
}

void hdmi_set_refresh_rate(uint32_t hz)
{
	uint8_t rate;

	if (hz == 0)
		rate = ADV7533_LOW_REFRESH_RATE_NONE;
	else if (hz <= 24)
		rate = ADV7533_LOW_REFRESH_RATE_24HZ;
	else if (hz <= 25)
		rate = ADV7533_LOW_REFRESH_RATE_25HZ;
	else if (hz <= 30)
		rate = ADV7533_LOW_REFRESH_RATE_30HZ;
	else
		rate = ADV7533_LOW_REFRESH_RATE_NONE;

	hdmi_update_bits(ADV7533_REG_INFOFRAME_UPDATE,
			 ADV7533_LOW_REFRESH_RATE_MASK,
			 rate << ADV7533_LOW_REFRESH_RATE_SHIFT);
}

/* Frames, or fields of an interlaced mode, per second, rounded */
static uint32_t hdmi_refresh_rate(uint32_t vic, const struct dsi_timing *timing)
{
	uint32_t frame = timing->htotal * timing->vtotal;
	uint32_t clock;

	if (dsi_get_vic_pixel_clock(vic, 24, &clock) != 0)
		return 0;

	/* The DSI clock in 100 Hz units, 4 clocks a pixel at 24 bpp on 3 lanes */
	clock *= 100 / 4;
	if (timing->interlaced)
		clock *= 2;

	return (clock + frame / 2) / frame;
}

int hdmi_connect(uint32_t vic)
{
	constexpr uint32_t lanes = 3;

	struct dsi_timing timing;
	bool known;
	int i;

	hdmi_update_bits(ADV7533_REG_POWER, ADV7533_POWER_POWER_DOWN, 0);

	hdmi_update_bits(ADV7533_REG_POWER2, ADV7533_REG_POWER2_HPD_SRC_MASK,
			 ADV7533_REG_POWER2_HPD_SRC_HPD);

	for (i = 0; i < ARRAY_SIZE(adv7533_fixed_registers); i++)
		hdmi_write(adv7533_fixed_registers[i].reg,
			   adv7533_fixed_registers[i].val);

	for (i = 0; i < ARRAY_SIZE(adv7533_cec_fixed_registers); i++)
		hdmi_cec_write(adv7533_cec_fixed_registers[i].reg,
			       adv7533_cec_fixed_registers[i].val);

	/* Set number of dsi lanes */
	hdmi_cec_write(ADV7533_REG_CEC_DSI_LANES,
		       lanes << ADV7533_CEC_DSI_LANES_SHIFT);

	/* Set pixel clock divider mode */
	hdmi_cec_write(ADV7533_REG_CEC_DSI_CLOCK_DIV,
		       adv7533_clock_div_by_lanes[lanes - 2]
			       << ADV7533_CEC_DSI_CLOCK_DIV_SHIFT);

	known = dsi_get_vic_timing(vic, &timing) == 0;

	hdmi_set_interlaced_input(known && timing.interlaced);

	/*
	 * Regenerate the sync from the timing of the mode, the default of the
	 * Linux adv7533 driver. Interlaced modes keep the sync of the stream.
	 */
	if (known && !timing.interlaced)
		hdmi_set_timing_generator(&timing);
	else
		hdmi_set_timing_generator(nullptr);

	hdmi_set_refresh_rate(known ? hdmi_refresh_rate(vic, &timing) : 0);

	/* GC Packet Enable */
	hdmi_write(ADV7533_REG_PACKET_ENABLE0, ADV7533_PACKET_ENABLE_GC);

	/* Down Dither Output Colour Depth - 8 Bit (default) */
	hdmi_write(ADV7533_REG_DOWN_DITHER, ADV7533_DOWN_DITHER_8BIT);

	/*
	 * HDMI Output Settings
	 */
	/* Set HDMI/DVI Mode Select = HDMI Mode Enabled */
	hdmi_set_bit(ADV7533_REG_HDCP_HDMI_CFG, ADV7533_HDMI_CFG_MODE_HDMI);

	/*
	 * Leave the color depth unindicated. HDMI 1.4 allows a depth in the
	 * GC packet only for sinks that declare Deep Color.
	 */
	hdmi_clr_bit(ADV7533_REG_GC(1), ADV7533_GC_COLOR_DEPTH_MASK);

	/* Set Active Format Aspect Ratio = 16:9 (Center) */
	hdmi_clr_bit(ADV7533_REG_AVI_INFOFRAME(1),
		     ADV7533_AVI_INFOFRAME1_AR_MASK);
	hdmi_set_bit(ADV7533_REG_AVI_INFOFRAME(1),
		     ADV7533_AVI_INFOFRAME1_AR_16_9_CENTER);

	/*
	 * The IFTU sends limited range RGB, the default of the CE formats.
	 * CEA-861 allows another range only for sinks whose EDID can select it.
	 */
	hdmi_set_rgb_quantization_range(HDMI_QUANTIZATION_RANGE_DEFAULT);

	/* Name the source, TVs show the product and use the game picture mode */
	hdmi_set_spd(HDMI_SPD_DEFAULT_VENDOR, HDMI_SPD_DEFAULT_PRODUCT,
		     HDMI_SPD_SOURCE_GAME);

	/* Set V1P2 Enable = +1.2V */
	hdmi_set_bit(ADV7533_REG_V1P2, ADV7533_V1P2_ENABLE);

	/* Send the video, the black image may be left on from before */
	hdmi_clr_bit(ADV7533_REG_BLACK_IMAGE, ADV7533_BLACK_IMAGE_ENABLE);

	/* Disable test mode */
	hdmi_cec_clr_bit(ADV7533_REG_CEC_TEST_MODE,
			 ADV7533_CEC_TEST_MODE_ENABLE);

	/* Enable hdmi */
	hdmi_cec_write(ADV7533_REG_CEC_HDMI_ENABLE, ADV7533_CEC_HDMI_ENABLE);

	/* Let the TV lock onto the link before the HDCP handshake */
	if (!POLL_UNTIL_US(hdmi_read(ADV7533_REG_STATUS) &
				   ADV7533_STATUS_RX_SENSE,
			   HDMI_LINK_TIMEOUT_US))
		return -1;

	if (!POLL_UNTIL_US(hdmi_read(ADV7533_REG_PLL_STATUS) &
				   ADV7533_PLL_STATUS_LOCKED,
			   HDMI_LINK_TIMEOUT_US))
		return -1;

	mdelay(HDMI_LINK_SETTLE_MS);

	/*
	 * The ADV7533 of retail units has a bit set in its one-time
	 * programmable memory that keeps HDCP from being disabled: the TV
	 * only gets a black image unless the frames are encrypted, the test
	 * pattern of the chip included. So try the handshake again before
	 * giving up on it.
	 */
	for (i = 0; i < HDMI_HDCP_ATTEMPTS; i++) {
		if (hdmi_hdcp_start() == 0)
			return 0;
	}

	/* Plain frames, for a part without that bit */
	hdmi_hdcp_stop();
	return -1;
}

void hdmi_set_spd(const char *vendor, const char *product,
		  enum hdmi_spd_source source)
{
	uint8_t frame[HDMI_INFOFRAME_HEADER + HDMI_SPD_LENGTH] = {
		HDMI_INFOFRAME_TYPE_SPD,
		HDMI_SPD_VERSION,
		HDMI_SPD_LENGTH,
	};
	uint8_t sum = 0;
	uint32_t i;

	for (i = 0; i < HDMI_SPD_VENDOR_SIZE && vendor[i]; i++)
		frame[HDMI_SPD_VENDOR + i] = vendor[i];
	for (i = 0; i < HDMI_SPD_PRODUCT_SIZE && product[i]; i++)
		frame[HDMI_SPD_PRODUCT + i] = product[i];
	frame[HDMI_SPD_SOURCE] = source;

	/* All the bytes of an infoframe add up to 0 */
	for (i = 0; i < sizeof(frame); i++)
		sum += frame[i];
	frame[HDMI_INFOFRAME_CHECKSUM] = -sum;

	/* Like the Linux adv7511 driver, hold the packet while it changes */
	hdmi_clr_bit(ADV7533_REG_PACKET_ENABLE0, ADV7533_PACKET_ENABLE_SPD);
	for (i = 0; i < sizeof(frame); i++)
		hdmi_packet_write(ADV7533_PACKET_SPD(i), frame[i]);
	hdmi_set_bit(ADV7533_REG_PACKET_ENABLE0, ADV7533_PACKET_ENABLE_SPD);
}

void hdmi_clear_spd(void)
{
	hdmi_clr_bit(ADV7533_REG_PACKET_ENABLE0, ADV7533_PACKET_ENABLE_SPD);
}

void hdmi_set_aspect_ratio(enum hdmi_aspect_ratio aspect)
{
	hdmi_update_bits(ADV7533_REG_VIDEO_CFG, ADV7533_VIDEO_CFG_ASPECT_16_9,
			 aspect == HDMI_ASPECT_RATIO_16_9
				 ? ADV7533_VIDEO_CFG_ASPECT_16_9
				 : 0);

	/* The active format fills the picture */
	hdmi_update_bits(ADV7533_REG_AVI_INFOFRAME(1),
			 ADV7533_AVI_INFOFRAME1_PICTURE_ASPECT_MASK |
				 ADV7533_AVI_INFOFRAME1_ACTIVE_ASPECT_MASK,
			 aspect << ADV7533_AVI_INFOFRAME1_PICTURE_ASPECT_SHIFT |
				 ADV7533_AVI_INFOFRAME1_ACTIVE_ASPECT_PICTURE);
}

void hdmi_set_rgb_quantization_range(enum hdmi_quantization_range range)
{
	hdmi_update_bits(ADV7533_REG_AVI_INFOFRAME(2),
			 ADV7533_AVI_INFOFRAME2_Q_MASK,
			 range << ADV7533_AVI_INFOFRAME2_Q_SHIFT);
}
