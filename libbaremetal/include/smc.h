/* SPDX-License-Identifier: MIT */
#ifndef SMC_H
#define SMC_H

#include <stdint.h>

/* Secure monitor calls */
#define SMC_CDRAM_ENABLE		0x117
/*
 * The CDRAM keeps its data in self refresh, but nothing may access it until the exit.
 * Only for a suspend, an awake console takes about 6 mA more with it (measured on a Vita 1000)
 */
#define SMC_CDRAM_ENTER_SELF_REFRESH	0x118
#define SMC_CDRAM_EXIT_SELF_REFRESH	0x119
#define SMC_RESET_DEVICE		0x11A
/* Raises an interrupt in the secure world, the argument picks which */
#define SMC_SECURE_INTERRUPT		0x13C
/* The secure interrupt that finishes the eMMC reset */
#define SMC_SECURE_INTERRUPT_EMMC_RESET 3

/*
 * Write CONTROL and AUX of the second level cache, see l2c.h. The first one cleans and
 * invalidates the cache before. AUX only while the cache is off
 */
#define SMC_L2_CONTROL 0x16A
#define SMC_L2_AUX     0x16B

/* Call the secure monitor with cmd and four arguments, returns r0 */
uint32_t smc(uint32_t cmd, uint32_t arg1, uint32_t arg2, uint32_t arg3,
	     uint32_t arg4);

#endif
