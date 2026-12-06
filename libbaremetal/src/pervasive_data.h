#ifndef PERVASIVE_DATA_H
#define PERVASIVE_DATA_H

#include <stdint.h>

/* Bit 4 of the PLL configuration: the PLL is used, with these coefficients */
#define PERVASIVE_PIXEL_CLOCK_PLL_USED 0x10

struct pervasive_pixel_clock {
	uint32_t pll_config;
	uint32_t source;
	const uint32_t *pll_coefficient; /* 3 words */
	uint32_t divider[3];
	double frequency;	/* MHz */
	double pixel_frequency; /* MHz */
};

struct pervasive_pixel_clock_entry {
	uint32_t pixelclock; /* 100 Hz units */
	const struct pervasive_pixel_clock *clock;
};

#define PERVASIVE_PIXEL_CLOCK_COUNT 20

extern const struct pervasive_pixel_clock_entry
	pervasive_pixel_clocks[PERVASIVE_PIXEL_CLOCK_COUNT];

#endif
