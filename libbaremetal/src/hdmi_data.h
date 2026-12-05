#ifndef HDMI_DATA_H
#define HDMI_DATA_H

#include <stdint.h>

struct reg_sequence {
	uint8_t reg;
	uint8_t val;
};

/* Register values, as in the Linux adv7533 driver */
#define ADV7533_FIXED_REGISTER_COUNT	 6
#define ADV7533_CEC_FIXED_REGISTER_COUNT 5

extern const struct reg_sequence
	adv7533_fixed_registers[ADV7533_FIXED_REGISTER_COUNT];
extern const struct reg_sequence
	adv7533_cec_fixed_registers[ADV7533_CEC_FIXED_REGISTER_COUNT];

#endif
