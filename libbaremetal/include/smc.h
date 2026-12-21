/* SPDX-License-Identifier: MIT */
#ifndef SMC_H
#define SMC_H

#include <stdint.h>

/* Secure monitor calls */
#define SMC_CDRAM_ENABLE		0x117
#define SMC_RESET_DEVICE		0x11A
/* Raises an interrupt in the secure world, the argument picks which */
#define SMC_SECURE_INTERRUPT		0x13C
/* The secure interrupt that finishes the eMMC reset */
#define SMC_SECURE_INTERRUPT_EMMC_RESET 3

/* Call the secure monitor with cmd and four arguments, returns r0 */
uint32_t smc(uint32_t cmd, uint32_t arg1, uint32_t arg2, uint32_t arg3,
	     uint32_t arg4);

#endif
