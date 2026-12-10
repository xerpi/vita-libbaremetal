/* SPDX-License-Identifier: MIT */
#ifndef HDMI_H
#define HDMI_H

int hdmi_init(void);
int hdmi_get_hpd_state(void);
int hdmi_connect(void);

#endif
