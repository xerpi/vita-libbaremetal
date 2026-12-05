#ifndef DISPLAY_DATA_H
#define DISPLAY_DATA_H

#include "iftu.h"

extern const struct iftu_csc_params display_csc_identity;
extern const struct iftu_csc_params display_csc_bt709_ycbcr_to_rgb;
extern const struct iftu_csc_params display_csc_bt709_ypbpr_to_rgb;
extern const struct iftu_csc_params display_csc_rgb_full_to_limited;

#endif
