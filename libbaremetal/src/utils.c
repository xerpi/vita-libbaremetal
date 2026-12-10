/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include "utils.h"

uint32_t get_cpu_id(void)
{
	uint32_t mpidr;
	__asm__ volatile("mrc p15, 0, %0, c0, c0, 5\n\t" : "=r"(mpidr));
	return mpidr & 0xF;
}
