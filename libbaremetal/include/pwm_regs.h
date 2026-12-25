/* SPDX-License-Identifier: MIT */
#ifndef PWM_REGS_H
#define PWM_REGS_H

#include "utils.h"

/*
 * Two PWM channels. Both count the Sys Clock, see PERVASIVE_BASECLK_REG_SYS_CLOCK, and
 * have no gate or reset of their own. The outputs were not found: they reach no GPIO
 * port, no interrupt and no timer input.
 */
#define PWM_BASE(n) ((void *)(0xE20C0000 + (n) * 0x20))

#define PWM_REG_CONTROL	    0x00
#define PWM_REG_PERIOD	    0x04 /* In divided clocks, 16 bits, not minus 1 */
#define PWM_REG_DUTY	    0x08 /* Divided clocks of the high time, 16 bits */
#define PWM_REG_PERIOD_USED 0x0C /* Read only, the values that run now */
#define PWM_REG_DUTY_USED   0x10 /* Read only */

#define PWM_CONTROL_ENABLE	    BIT(0)
/*
 * Take PERIOD and DUTY at the end of the running period. The bit is 0 again then. With a
 * duty of 0 or of a whole period it never is, until other values are written. With a
 * period of 0 it is at once.
 */
#define PWM_CONTROL_UPDATE	    BIT(1)
/* Likely the level of the output while the duty is 0, and while the period is 0 */
#define PWM_CONTROL_LEVEL_NO_DUTY   BIT(8)
#define PWM_CONTROL_LEVEL_NO_PERIOD BIT(9)
/*
 * Divides the Sys Clock before it is counted, minus 1. It is locked while ENABLE is 1. The
 * write that sets ENABLE can still change it.
 */
#define PWM_CONTROL_DIVIDER_MASK    GENMASK(19, 16)

#endif
