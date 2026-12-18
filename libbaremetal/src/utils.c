/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include "utils.h"

/* CPU ID in MPIDR, bits 1 to 0 on the Cortex-A9, bits 3 and 2 read as zero */
#define MPIDR_CPU_ID_MASK 0xF

uint32_t get_cpu_id(void)
{
	uint32_t mpidr;
	__asm__ volatile("mrc p15, 0, %0, c0, c0, 5\n\t" : "=r"(mpidr));
	return mpidr & MPIDR_CPU_ID_MASK;
}
