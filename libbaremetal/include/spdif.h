/* SPDX-License-Identifier: MIT */
#ifndef SPDIF_H
#define SPDIF_H

#include "dmac.h"

/* The S/PDIF output, which brings the sound to the HDMI chip. 16 bit stereo at 48 kHz */
void spdif_start(void);
void spdif_stop(void);
/* Where the DMA controller sends the samples */
struct dmac_device spdif_get_dmac_device(void);

#endif
