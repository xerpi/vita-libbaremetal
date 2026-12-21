/* SPDX-License-Identifier: MIT */
#ifndef SYSROOT_H
#define SYSROOT_H

#include <stdint.h>

struct kbl_param;

/*
 * How the board wires the multi connector to USB bus 2. Both kinds have a
 * power pin and a host pin, the first one also a bus reset line. The PSTV
 * has none.
 */
enum sysroot_multi_connector {
	SYSROOT_MULTI_CONNECTOR_NONE,
	SYSROOT_MULTI_CONNECTOR_KIND1,
	SYSROOT_MULTI_CONNECTOR_KIND2,
};

void sysroot_init(const struct kbl_param *kbl_param);
uint32_t sysroot_get_hardware_info(void);
bool sysroot_model_is_vita(void);
bool sysroot_model_is_dolce(void);
bool sysroot_model_is_vita2k(void);
bool sysroot_model_is_diag(void);
bool sysroot_is_au_codec_ic_conexant(void);
bool sysroot_panel_is_lcd(void);

enum sysroot_multi_connector sysroot_get_multi_connector(void);

#endif
