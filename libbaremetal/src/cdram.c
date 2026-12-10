/* SPDX-License-Identifier: MIT */
#include "cdram.h"
#include "utils.h"

void cdram_enable(void)
{
	smc(SMC_CDRAM_ENABLE, 0, 0, 0, 0);
}
