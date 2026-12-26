/* SPDX-License-Identifier: MIT */
#ifndef BUS_H
#define BUS_H

#include <stdint.h>
#include "utils.h"

/*
 * The buses that connect the blocks of the SoC. They are Sonics interconnects, the
 * registers are 64 bits wide and look like the ones in the omap_l3_smx driver of Linux.
 * There is nothing to set up for a driver. The error words help to find an access that
 * failed: they say which initiator made it and which way it took. The address is in the
 * error words of the devices, see bus_error.h.
 *
 * Only the blocks here can be read, the others of a bus end with a data abort. A read
 * of the page of the development kit bus at 0xEC500000 hangs, and one of the sample rate
 * converter bus at 0xED700000 needs the clock of a converter.
 */
#define BUS_MAIN	    ((void *)0xEC000000) /* ARM cores, memory */
#define BUS_CENTER	    ((void *)0xEC100000)
#define BUS_VIDEO	    ((void *)0xEC200000)
#define BUS_IFTU	    ((void *)0xEC300000)
#define BUS_VIP		    ((void *)0xEC400000)
#define BUS_DMAC	    ((void *)0xEC600000) /* DMAC0 and 1 */
#define BUS_IO_SLAVE	    ((void *)0xED000000) /* The way to the registers */
#define BUS_IO_MASTER	    ((void *)0xED100000)
#define BUS_PERVASIVE	    ((void *)0xED200000)
#define BUS_MISC_IO	    ((void *)0xED300000) /* UART, GPIO, timers, PWM */
#define BUS_NORTH_IO_MASTER ((void *)0xED400000) /* DMAC4, 5, SDIF 1 to 3 */
#define BUS_AUDIO	    ((void *)0xED500000)
#define BUS_NORTH_IO_SLAVE  ((void *)0xED600000)
#define BUS_SRC		    ((void *)0xED700000)
#define BUS_GPU_REGISTER    ((void *)0xED800000)
#define BUS_IFTU_REGISTER   ((void *)0xED900000)
#define BUS_CAMERA_SLAVE    ((void *)0xEE000000)
#define BUS_CAMERA_MASTER   ((void *)0xEE100000)
#define BUS_USB_SLAVE	    ((void *)0xEE200000)
#define BUS_USB_MASTER	    ((void *)0xEE300000)
#define BUS_SUB_LCD_SLAVE   ((void *)0xEE400000)
#define BUS_SUB_LCD_MASTER  ((void *)0xEE500000)
#define BUS_CAMERA_REGISTER ((void *)0xEE600000)

/*
 * Errors of a bus, read only. In word 0 bit n is the initiator n of the bus and bit 16 + n
 * the entry n from another bus. In word 1 bit n is the target n. A bit stays set.
 *
 * Initiators 0 and 1 of the main bus are two ports for all ARM cores, one core uses both.
 * With the first error the interrupt 32 gets pending.
 */
#define BUS_REG_COMPONENT      0x000
#define BUS_REG_CORE	       0x018
#define BUS_REG_FLAG_MASK(n)   (0x100 + 0x20 * (n)) /* 0 to 4 */
#define BUS_REG_FLAG_STATUS(n) (0x110 + 0x20 * (n))
#define BUS_FLAG_INITIATOR(n)  BIT(n)
#define BUS_FLAG_OTHER_BUS(n)  BIT(16 + (n))

/* One block for each initiator, and one for each entry from another bus */
#define BUS_INITIATOR(n) (0x10000 + 0x400 * (n))
#define BUS_OTHER_BUS(n) (0x18000 + 0x400 * (n))

#define BUS_AGENT_REG_COMPONENT	 0x000
#define BUS_AGENT_REG_CORE	 0x018
#define BUS_AGENT_REG_CONTROL	 0x020 /* Read only */
#define BUS_AGENT_REG_STATUS	 0x028 /* Write the bits back to clear them */
#define BUS_AGENT_REG_ERROR_LOG	 0x058 /* The same */
#define BUS_AGENT_REG_ERROR_ADDR 0x060 /* Stays 0 for a read of the ARM */

#define BUS_AGENT_STATUS_ACTIVE	     BIT(4)  /* A request is running */
#define BUS_AGENT_STATUS_ERROR	     BIT(29) /* An answer with an error */
#define BUS_AGENT_LOG_INITIATOR_MASK GENMASK(15, 8)
#define BUS_AGENT_LOG_CODE_MASK	     GENMASK(27, 24) /* 4: error answer */
#define BUS_AGENT_LOG_SECONDARY	     BIT(30)
#define BUS_AGENT_LOG_MULTI BIT(31) /* More errors since the last clear */

/*
 * The firewall in front of target n, and the one of the bus registers. Not every target
 * has one: the DMA controllers, Pervasive and others decide on their own who may use them.
 */
#define BUS_FIREWALL(n)	 (0x30000 + 0x400 * (n))
#define BUS_FIREWALL_BUS 0x3C000

/* The first access that was refused. Write the bits back to clear it */
#define BUS_FIREWALL_REG_ERROR_LOG 0x020
#define BUS_FIREWALL_REG_CONTROL   0x028 /* Read only, 0x43000000 */

#define BUS_FIREWALL_LOG_COMMAND_MASK	GENMASK(2, 0) /* BUS_ERROR_COMMAND_* */
#define BUS_FIREWALL_LOG_REGION_MASK	GENMASK(6, 4)
#define BUS_FIREWALL_LOG_INITIATOR_MASK GENMASK(15, 8)
#define BUS_FIREWALL_LOG_CODE_MASK	GENMASK(27, 24) /* 3: not allowed */
#define BUS_FIREWALL_LOG_SECONDARY	BIT(30)
#define BUS_FIREWALL_LOG_MULTI		BIT(31) /* More since the last clear */
/* Values of INITIATOR on the main bus: the two ARM ports, and entry n */
#define BUS_FIREWALL_INITIATOR_ARM(n)	(0x40 + 4 * (n))
#define BUS_FIREWALL_INITIATOR_OTHER_BUS(n) (0x60 + (n))

#endif
