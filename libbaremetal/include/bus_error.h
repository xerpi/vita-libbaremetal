/* SPDX-License-Identifier: MIT */
#ifndef BUS_ERROR_H
#define BUS_ERROR_H

#include "utils.h"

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
