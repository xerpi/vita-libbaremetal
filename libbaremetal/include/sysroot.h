/* SPDX-License-Identifier: MIT */
#ifndef SYSROOT_H
#define SYSROOT_H

#include <stdint.h>

struct kbl_param;

void sysroot_init(const struct kbl_param *kbl_param);
uint32_t sysroot_get_hardware_info(void);
bool sysroot_model_is_vita(void);
bool sysroot_model_is_dolce(void);
bool sysroot_model_is_vita2k(void);
bool sysroot_model_is_diag(void);
bool sysroot_is_au_codec_ic_conexant(void);
bool sysroot_panel_is_lcd(void);

#endif
