/* SPDX-License-Identifier: MIT */
#ifndef MIPI_DCS_H
#define MIPI_DCS_H

#include "utils.h"

/* MIPI Display Command Set commands, named as in Linux include/video/mipi_display.h */
#define MIPI_DCS_GET_POWER_MODE	  0x0A
#define MIPI_DCS_ENTER_SLEEP_MODE 0x10
#define MIPI_DCS_EXIT_SLEEP_MODE  0x11
#define MIPI_DCS_SET_GAMMA_CURVE  0x26
#define MIPI_DCS_SET_DISPLAY_OFF  0x28
#define MIPI_DCS_SET_DISPLAY_ON	  0x29
#define MIPI_DCS_READ_DDB_START	  0xA1

/* MIPI_DCS_GET_POWER_MODE reply bits, as in Linux drm_mipi_dbi.c */
#define MIPI_DCS_POWER_MODE_DISPLAY	  BIT(2)
#define MIPI_DCS_POWER_MODE_NORMAL_MODE	  BIT(3)
#define MIPI_DCS_POWER_MODE_SLEEP_OUT	  BIT(4)
#define MIPI_DCS_POWER_MODE_PARTIAL_MODE  BIT(5)
#define MIPI_DCS_POWER_MODE_IDLE_MODE	  BIT(6)
#define MIPI_DCS_POWER_MODE_RESERVED_MASK (BIT(0) | BIT(1) | BIT(7))

#endif
