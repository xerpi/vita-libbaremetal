/* SPDX-License-Identifier: MIT */
#ifndef CDRAM_H
#define CDRAM_H

/* Physical address of the CDRAM, usable after cdram_enable() */
#define CDRAM_BASE 0x20000000

void cdram_enable(void);

#endif
