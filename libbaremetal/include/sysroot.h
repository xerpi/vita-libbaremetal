/* SPDX-License-Identifier: MIT */
#ifndef SYSROOT_H
#define SYSROOT_H

#include <stdint.h>

struct kbl_param;

void sysroot_init(const struct kbl_param *kbl_param);
uint32_t sysroot_get_hardware_info(void);
bool sysroot_model_is_vita(void);
bool sysroot_model_is_dolce(void);
/* The two board models known to be a Vita 2000, 0x80 and 0x82 */
bool sysroot_model_is_vita2k(void);
/*
 * Any model number from the Vita 2000 on, with the later 0x90 boards too. The
 * chip settings that changed with the Vita 2000 go by this one.
 */
bool sysroot_model_is_vita2k_or_later(void);
bool sysroot_model_is_diag(void);
bool sysroot_is_au_codec_ic_conexant(void);
bool sysroot_panel_is_lcd(void);

#endif
