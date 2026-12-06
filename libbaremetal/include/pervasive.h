#ifndef PERVASIVE_H
#define PERVASIVE_H

#include <stdint.h>

/* The SoC revision is in these bits of pervasive_get_soc_revision() */
#define PERVASIVE_SOC_REVISION_MASK 0x1FF00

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
void pervasive_dsi_misc_unk_enable(int bus);
void pervasive_dsi_misc_unk_disable(int bus);

void pervasive_hdmi_clock_set_enabled(bool enable);

int pervasive_msif_get_card_insert_state(void);
uint32_t pervasive_msif_unk(void);
void pervasive_msif_set_clock(uint32_t clock);

void pervasive_sdif_misc_0x110_0x11C(int bus, uint32_t value);
void pervasive_sdif_misc_0x124(int bus, uint32_t value);
void pervasive_sdif_misc_0x310(int bus, uint32_t value);

#endif
