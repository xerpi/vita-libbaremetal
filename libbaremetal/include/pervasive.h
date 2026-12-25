/* SPDX-License-Identifier: MIT */
#ifndef PERVASIVE_H
#define PERVASIVE_H

#include <stdint.h>
#include "utils.h"

/* The SoC revision is in these bits of pervasive_get_soc_revision() */
#define PERVASIVE_SOC_REVISION_MASK 0x1FF00
#define PERVASIVE_SOC_REVISION_0    0x00000
#define PERVASIVE_SOC_REVISION_1    0x00100

/* Clock gate and reset bits of a USB bus, see usb_phy.h */
#define PERVASIVE_USB_HOST   BIT(0) /* The host controller */
#define PERVASIVE_USB_DEVICE BIT(1) /* The device controller */
#define PERVASIVE_USB_PHY    BIT(3) /* The PHY both controllers share */
#define PERVASIVE_USB_ALL \
	(PERVASIVE_USB_HOST | PERVASIVE_USB_DEVICE | PERVASIVE_USB_PHY)

/* What pervasive_usb_set_mode() takes: which controller drives the PHY */
#define PERVASIVE_USB_MODE_HOST	  0
#define PERVASIVE_USB_MODE_DEVICE 1

/*
 * What pervasive_usb_set_port_control() takes. Parked powers the PHY down:
 * its ready bit drops and a connected device sees the bus go away.
 */
#define PERVASIVE_USB_PORT_CONTROL_ON	  0 /* A controller uses the bus */
#define PERVASIVE_USB_PORT_CONTROL_PARKED 2

/*
 * What pervasive_msif_set_clock() takes: the clock for one memory card bus
 * mode and PERVASIVE_MSIF_CLOCK_FAST. The clocks are 12, 24 and 48 MHz
 * without it. With it they are 18.5, 37 and 55.5 MHz, less the spread
 * spectrum of the 37 MHz clock the SoC gets, which its CPU clock comes from
 * too. The bus modes use it for their full rate.
 */
#define PERVASIVE_MSIF_CLOCK_SERIAL	0
#define PERVASIVE_MSIF_CLOCK_PARALLEL_4 1
#define PERVASIVE_MSIF_CLOCK_PARALLEL_8 2
#define PERVASIVE_MSIF_CLOCK_FAST	BIT(2)

/* The pending bits pervasive_msif_clear_interrupt() returns */
#define PERVASIVE_MSIF_CARD_REMOVED  BIT(0)
#define PERVASIVE_MSIF_CARD_INSERTED BIT(1)

/*
 * Clock gate bits of the display pipeline of a DSI port. An access to the IFTU,
 * its plane B or the DSI port hangs the bus without the clock of the IFTU, of
 * plane B or of the timing generator.
 */
#define PERVASIVE_DSI_CLOCK_IFTU    BIT(0) /* The IFTU with both planes */
#define PERVASIVE_DSI_CLOCK_TIMING  BIT(1) /* The timing generator */
#define PERVASIVE_DSI_CLOCK_PACKET  BIT(2) /* The part that sends the packets */
#define PERVASIVE_DSI_CLOCK_PLANE_B BIT(3) /* Plane B of the IFTU, needs IFTU */
#define PERVASIVE_DSI_CLOCK_ALL                                  \
	(PERVASIVE_DSI_CLOCK_IFTU | PERVASIVE_DSI_CLOCK_TIMING | \
	 PERVASIVE_DSI_CLOCK_PACKET | PERVASIVE_DSI_CLOCK_PLANE_B)

/* And its reset bits, plane B has none of its own */
#define PERVASIVE_DSI_RESET_IFTU   BIT(0)
#define PERVASIVE_DSI_RESET_TIMING BIT(1)
#define PERVASIVE_DSI_RESET_PACKET BIT(2)
#define PERVASIVE_DSI_RESET_ALL                                  \
	(PERVASIVE_DSI_RESET_IFTU | PERVASIVE_DSI_RESET_TIMING | \
	 PERVASIVE_DSI_RESET_PACKET)

uint32_t pervasive_get_soc_revision(void);

void pervasive_uart_clock_enable(int port);
void pervasive_uart_reset_disable(int port);

void pervasive_gpio_clock_enable(void);
void pervasive_gpio_reset_disable(void);

void pervasive_i2c_clock_enable(int port);
void pervasive_i2c_reset_disable(int port);

void pervasive_spi_clock_enable(int port);
void pervasive_spi_clock_disable(int port);
void pervasive_spi_reset_disable(int port);

/* The I2S ports of enum i2s_port, a reset puts the registers back */
void pervasive_i2s_clock_enable(int port);
void pervasive_i2s_clock_disable(int port);
void pervasive_i2s_reset_enable(int port);
void pervasive_i2s_reset_disable(int port);

void pervasive_spdif_clock_enable(void);
void pervasive_spdif_clock_disable(void);
void pervasive_spdif_reset_enable(void);
void pervasive_spdif_reset_disable(void);

/* Clock gate and reset bits of a DSI port, PERVASIVE_DSI_* masks */
void pervasive_dsi_clock_enable(int port, uint32_t mask);
void pervasive_dsi_reset_disable(int port, uint32_t mask);
void pervasive_dsi_reset_enable(int port, uint32_t mask);
/* True when the port is clocked and out of reset, its registers answer */
bool pervasive_dsi_is_running(int port);

void pervasive_msif_clock_enable(void);
void pervasive_msif_clock_disable(void);
void pervasive_msif_reset_disable(void);
void pervasive_msif_reset_enable(void);

void pervasive_sdif_clock_enable(int port);
void pervasive_sdif_clock_disable(int port);
void pervasive_sdif_reset_disable(int port);
void pervasive_sdif_reset_enable(int port);
/* The port has its clock and is out of reset, so its registers answer */
bool pervasive_sdif_is_running(int port);

/* Clock gate and reset bits of a USB bus, PERVASIVE_USB_* masks */
void pervasive_usb_clock_enable(int port, uint32_t mask);
void pervasive_usb_clock_disable(int port, uint32_t mask);
void pervasive_usb_reset_enable(int port, uint32_t mask);
void pervasive_usb_reset_disable(int port, uint32_t mask);
/* Which controller drives the PHY of a bus, a PERVASIVE_USB_MODE_* value */
void pervasive_usb_set_mode(int port, uint32_t value);
/* The 2 bit port control field of a bus, PERVASIVE_USB_PORT_CONTROL_* */
void pervasive_usb_set_port_control(int port, uint32_t value);
/* Two PHY settings of a bus, the values come from usb_phy.c */
void pervasive_usb_set_phy_config(int port, uint32_t config0, uint32_t config1);
/* True once the USB PHY of a bus is up */
bool pervasive_usb_phy_ready(int port);
/* True while VBUS is on the bus */
bool pervasive_usb_vbus(int port);

void pervasive_dsi_set_pixel_clock(int port, int pixelclock);
void pervasive_dsi_control_clear(int port);
void pervasive_dsi_control_set(int port);

/* The clock pin of the audio codec, 24.576 MHz */
void pervasive_audio_codec_clock_set_enabled(bool enable);

/* HDMI CEC clock output */
void pervasive_cec_clock_out_set_enabled(bool enable);

/* True while a memory card is in the slot */
bool pervasive_msif_card_inserted(void);
/* Returns the pending memory card insert and remove bits, and clears them */
uint32_t pervasive_msif_clear_interrupt(void);
void pervasive_msif_set_clock(uint32_t clock);

void pervasive_sdif_set_config(int port, uint32_t value);
/* value 1 runs the port at 1.8 V, 0 at 3.3 V */
void pervasive_sdif_set_1v8(int port, uint32_t value);
void pervasive_sdif_set_mode(int port, uint32_t value);

#endif
