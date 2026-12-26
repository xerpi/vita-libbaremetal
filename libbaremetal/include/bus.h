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
 * error words of the devices, see BUS_ERROR_ATTRIBUTE_* below.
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

/*
 * The bus error attribute words. Many blocks keep the address of a refused access
 * in one register and these fields in another one. Only the first error is kept
 * until the word is cleared, most blocks do that with a write of 0.
 */
#define BUS_ERROR_ATTRIBUTE_NO_REGISTER	 BIT(0) /* Nothing at this address */
#define BUS_ERROR_ATTRIBUTE_NOT_ALLOWED	 BIT(2)
#define BUS_ERROR_ATTRIBUTE_BURST	 BIT(3) /* Not possible as a burst */
#define BUS_ERROR_ATTRIBUTE_COMMAND_MASK GENMASK(10, 8)
#define BUS_ERROR_ATTRIBUTE_MASTER_MASK	 GENMASK(21, 16)
#define BUS_ERROR_ATTRIBUTE_INFO_MASK	 GENMASK(31, 23) /* Purpose unknown */

/* Values of COMMAND, the commands of an OCP bus */
#define BUS_ERROR_COMMAND_IDLE		    0
#define BUS_ERROR_COMMAND_WRITE		    1
#define BUS_ERROR_COMMAND_READ		    2
#define BUS_ERROR_COMMAND_READ_EXCLUSIVE    3
#define BUS_ERROR_COMMAND_READ_LINKED	    4
#define BUS_ERROR_COMMAND_WRITE_NON_POSTED  5
#define BUS_ERROR_COMMAND_WRITE_CONDITIONAL 6
#define BUS_ERROR_COMMAND_BROADCAST	    7

/* Values of MASTER, who made the access. The others are not used */
#define BUS_ERROR_MASTER_CPU(n)		  (1 + (n))  /* ARM core 0 to 3 */
#define BUS_ERROR_MASTER_L2		  5	     /* L2 cache of the ARM */
#define BUS_ERROR_MASTER_DMAC(n)	  (16 + (n)) /* DMA controller 0 to 5 */
#define BUS_ERROR_MASTER_CMEP		  22 /* The security processor */
#define BUS_ERROR_MASTER_GPU		  23
#define BUS_ERROR_MASTER_VENEZIA	  24
#define BUS_ERROR_MASTER_VIP_VDPD	  25
#define BUS_ERROR_MASTER_VIP_VDPM	  26
#define BUS_ERROR_MASTER_VIP_BAP	  27
#define BUS_ERROR_MASTER_IFTU(bus, plane) (29 + 2 * (bus) + (plane))
#define BUS_ERROR_MASTER_IFTU2		  33
#define BUS_ERROR_MASTER_USB1_EHCI	  36
#define BUS_ERROR_MASTER_USB1_OHCI	  37
#define BUS_ERROR_MASTER_CAMERA(n)	  (39 + (n)) /* Camera port 0 and 1 */
#define BUS_ERROR_MASTER_LCD_DMAC	  42
#define BUS_ERROR_MASTER_PERFORMANCE	  43
#define BUS_ERROR_MASTER_USB2_DEVICE	  44
#define BUS_ERROR_MASTER_SUB_LCD	  45
#define BUS_ERROR_MASTER_DMAC6		  46
#define BUS_ERROR_MASTER_USB0_EHCI	  47
#define BUS_ERROR_MASTER_USB0_OHCI	  48
#define BUS_ERROR_MASTER_USB2_EHCI	  49
#define BUS_ERROR_MASTER_USB2_OHCI	  50
#define BUS_ERROR_MASTER_USB0_DEVICE	  51
#define BUS_ERROR_MASTER_USB1_DEVICE	  55
#define BUS_ERROR_MASTER_SDIF(n)	  (59 + (n)) /* SDIF 0 to 3 */
#define BUS_ERROR_MASTER_MSIF		  63

#endif
