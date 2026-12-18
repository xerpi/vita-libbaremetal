/* SPDX-License-Identifier: MIT */
#ifndef PERVASIVE_H
#define PERVASIVE_H

#include <stdint.h>

/* The SoC revision is in these bits of pervasive_get_soc_revision() */
#define PERVASIVE_SOC_REVISION_MASK 0x1FF00
#define PERVASIVE_SOC_REVISION_0    0x00000
#define PERVASIVE_SOC_REVISION_1    0x00100

uint32_t pervasive_get_soc_revision(void);

void pervasive_clock_enable_uart(int bus);
void pervasive_reset_exit_uart(int bus);

void pervasive_clock_enable_gpio(void);
void pervasive_reset_exit_gpio(void);

void pervasive_clock_enable_i2c(int bus);
void pervasive_reset_exit_i2c(int bus);

void pervasive_clock_enable_spi(int bus);
void pervasive_clock_disable_spi(int bus);
void pervasive_reset_exit_spi(int bus);

/* Clock gate and reset bits of the display pipeline of a DSI bus */
#define PERVASIVE_DSI_CLOCK_ALL 0xF
#define PERVASIVE_DSI_RESET_ALL 0x7

void pervasive_clock_enable_dsi(int bus, uint32_t mask);
void pervasive_reset_exit_dsi(int bus, uint32_t mask);

void pervasive_clock_enable_msif(void);
void pervasive_clock_disable_msif(void);
void pervasive_reset_exit_msif(void);
void pervasive_reset_enter_msif(void);

void pervasive_clock_enable_sdif(int bus);
void pervasive_clock_disable_sdif(int bus);
void pervasive_reset_exit_sdif(int bus);
void pervasive_reset_enter_sdif(int bus);

void pervasive_dsi_set_pixelclock(int bus, int pixelclock);
void pervasive_dsi_control_clear(int bus);
void pervasive_dsi_control_set(int bus);

/* HDMI CEC clock output */
void pervasive_cec_clock_out_set_enabled(bool enable);

int pervasive_msif_get_card_insert_state(void);
/* Returns the pending memory card insert and remove bits, and clears them */
uint32_t pervasive_msif_clear_interrupt(void);
void pervasive_msif_set_clock(uint32_t clock);

void pervasive_sdif_set_config(int bus, uint32_t value);
/* value 1 runs the bus at 1.8 V, 0 at 3.3 V */
void pervasive_sdif_set_1v8(int bus, uint32_t value);
void pervasive_sdif_set_mode(int bus, uint32_t value);

#endif
