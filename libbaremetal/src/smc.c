/* SPDX-License-Identifier: MIT */
#include "smc.h"

uint32_t smc(uint32_t cmd, uint32_t arg1, uint32_t arg2, uint32_t arg3,
	     uint32_t arg4)
{
	register uint32_t r0 __asm__("r0") = arg1;
	register uint32_t r1 __asm__("r1") = arg2;
	register uint32_t r2 __asm__("r2") = arg3;
	register uint32_t r3 __asm__("r3") = arg4;
	register uint32_t r12 __asm__("r12") = cmd;

	/* The monitor returns with other values in r2, r3 and r12 */
	__asm__ volatile("smc #0\n\t"
			 : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3), "+r"(r12));

	return r0;
}
