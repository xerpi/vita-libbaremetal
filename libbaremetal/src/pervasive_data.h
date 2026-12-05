#ifndef PERVASIVE_DATA_H
#define PERVASIVE_DATA_H

#include <stdint.h>

struct pervasive_dsi_timing_subinfo {
	uint32_t unk00;
	uint32_t unk04;
	uint32_t unk08;
};

struct pervasive_dsi_timing_info {
	uint32_t baseclk_0x24_value;
	uint32_t unk04;
	const struct pervasive_dsi_timing_subinfo *subinfo;
	uint32_t unk0C;
	uint32_t unk10;
	uint32_t unk14;
	uint32_t unk18;
	uint32_t unk1C;
	uint32_t unk20;
	uint32_t unk24;
};

struct pervasive_dsi_timing_lookup {
	uint32_t pixelclock;
	const struct pervasive_dsi_timing_info *timing_info;
};

#define PERVASIVE_DSI_TIMING_COUNT 20

extern const struct pervasive_dsi_timing_lookup
	pervasive_dsi_timing_info_lookup[PERVASIVE_DSI_TIMING_COUNT];

#endif
