/* SPDX-License-Identifier: MIT */
#ifndef PERVASIVE_H
#define PERVASIVE_H

#include <stdint.h>
#include "utils.h"

/*
 * All known registers of the Pervasive pages: clocks, clock gates, resets, and
 * settings that belong to other blocks. Not all of them are used by the library.
 *
 * "Secure" means that the normal world, where a payload runs, reads 0 and cannot
 * change it. UNK is a register or bit that can be written and has no known purpose,
 * nothing we could measure changes with it. Registers that are not here read 0.
 *
 * All rates are without the spread spectrum of the clock generator, see
 * clockgen.c. With it, all clocks made from the 37 MHz are slower by half of its value on
 * average, up to 1.5 %.
 *
 * The clocks come from the clock generator, a chip outside of the SoC:
 *
 *   37 MHz --+-- PLL 1, * 36 = 1332 MHz --+-- / 3 = 444 MHz: ARM
 *            |                            +-- / 4 = 333 MHz: ARM, DRAM, Compat and
 *            |                            |      most others
 *            |                            +-- / 5 = 266.4 MHz: camera bus, DMAC5,
 *            |                            |      sample rate converters, GPU
 *            |                            +-- / 6 = 222 MHz: Sys Clock, main bus,
 *            |                            |      Compat, Venezia, Vip, GPU, MSIF
 *            |                            +-- / 7 = 190.29 MHz: Sys Clock, UART,
 *            |                                   GPU, SDIF and SPI
 *            +-- PLL 2, * 27 / 2 = 499.5 MHz: ARM
 *            +-- MSIF, timers
 *   48 MHz ----- SDIF, SPI 1 and 2, UART, USB, MSIF, timers
 *   27 MHz ----- pixel clock PLLs of both DSI ports, CEC, sub LCD, timers
 *   24.576 or 22.5792 MHz ----- I2S, S/PDIF, audio codec, timers
 *
 * GPIO 0, the PWM, the word and long timers and the register side of many blocks use
 * the Sys Clock, I2C and most bus masters use the main bus or its half, the I/O bus.
 */
#define PERVASIVE_MISC_BASE	  ((void *)0xE3100000)
#define PERVASIVE_RESET_BASE	  ((void *)0xE3101000)
#define PERVASIVE_GATE_BASE	  ((void *)0xE3102000)
#define PERVASIVE_BASECLK_BASE	  ((void *)0xE3103000)
#define PERVASIVE_VID_BASE	  ((void *)0xE3104000)
#define PERVASIVE_UART_CLOCK_BASE ((void *)0xE3105000)
#define PERVASIVE_MAILBOX_BASE	  ((void *)0xE3106000)
#define PERVASIVE2_BASE		  ((void *)0xE3110000)

/*
 * Clock gates and resets
 */

/*
 * One register per device in each of the two pages, at 4 * number. Gate: 1 lets the
 * clock through. Reset: 1 holds the block in reset. To start a block open its gate,
 * then clear its reset. The bits are the same in both pages if nothing else is said,
 * and bit 0 only for most devices. The numbers are the ones of psp2ref
 * (github.com/SKGleba/psp2ref).
 *
 * An access to a block without its clock never ends. After about 21000 ARM clocks at
 * 333 MHz the bus gives up, and most blocks then fail until the next cold reset.
 */
enum pervasive_dev {
	PERVASIVE_DEV_ARM = 0,	       /* Secure, bits for each core */
	PERVASIVE_DEV_ARM_DEBUG = 1,   /* Secure, not sure */
	PERVASIVE_DEV_UNK_2 = 2,       /* Secure, 32 bits */
	PERVASIVE_DEV_GPU = 4,	       /* Bits 3:0 and 19:16, one per core */
	PERVASIVE_DEV_ALLEGREX = 8,    /* Secure, the MIPS processor */
	PERVASIVE_DEV_REGBUS = 9,      /* Secure, registers of the bus */
	PERVASIVE_DEV_COMPAT_RAM = 10, /* Secure, 2 MiB at 0x1C000000 */
	PERVASIVE_DEV_VENEZIA = 12,    /* PERVASIVE_VENEZIA_* */
	PERVASIVE_DEV_VIP = 13,
	PERVASIVE_DEV_DEBUG_SDIO0 = 16, /* Secure */
	PERVASIVE_DEV_DEBUG_SDIO1 = 17, /* Secure */
	PERVASIVE_DEV_DEBUG_PA = 18,	/* Secure */
	PERVASIVE_DEV_DEBUG_SDIO = 19,	/* Secure, common part */
	/* The DMA controllers are secure too */
	PERVASIVE_DEV_DMAC0 = 20,
	PERVASIVE_DEV_DMAC1 = 21,
	PERVASIVE_DEV_DMAC2 = 22,
	PERVASIVE_DEV_DMAC3 = 23,
	PERVASIVE_DEV_DMAC4 = 24,
	PERVASIVE_DEV_DMAC5 = 25,   /* With AES and random numbers */
	PERVASIVE_DEV_DMAC6 = 26,   /* Only on development kits */
	PERVASIVE_DEV_CAMERA0 = 28, /* CSI and CIF of the port */
	PERVASIVE_DEV_CAMERA1 = 29,
	PERVASIVE_DEV_DSI0 = 32, /* PERVASIVE_DSI_*, with IFTU0 */
	PERVASIVE_DEV_DSI1 = 33, /* PERVASIVE_DSI_*, with IFTU1 */
	PERVASIVE_DEV_IFTU2 = 34,
	PERVASIVE_DEV_SUB_LCD = 35,
	PERVASIVE_DEV_USB0 = 36, /* PERVASIVE_USB_* */
	PERVASIVE_DEV_USB1 = 37,
	PERVASIVE_DEV_USB2 = 38,
	PERVASIVE_DEV_SDIF0 = 40,
	PERVASIVE_DEV_SDIF1 = 41,
	PERVASIVE_DEV_SDIF2 = 42,
	PERVASIVE_DEV_SDIF3 = 43,
	PERVASIVE_DEV_MSIF = 44,
	/* I2S, in the order of the addresses, see i2s.h */
	PERVASIVE_DEV_I2S0 = 48,
	PERVASIVE_DEV_I2S1 = 49,
	PERVASIVE_DEV_I2S2 = 50,
	PERVASIVE_DEV_I2S3 = 51, /* Makes the clock for 0, 1 and 7 */
	PERVASIVE_DEV_I2S5 = 52, /* Makes the clock for 2 and 4 */
	PERVASIVE_DEV_I2S4 = 53,
	PERVASIVE_DEV_I2S6 = 54, /* There are no registers behind it */
	PERVASIVE_DEV_I2S7 = 55,
	PERVASIVE_DEV_SRC0 = 56, /* Sample rate converters */
	PERVASIVE_DEV_SRC1 = 57,
	PERVASIVE_DEV_SRC2 = 58,
	PERVASIVE_DEV_SPDIF = 60,
	PERVASIVE_DEV_GPIO = 64,
	PERVASIVE_DEV_SPI0 = 65,
	PERVASIVE_DEV_SPI1 = 66,
	PERVASIVE_DEV_SPI2 = 67,
	PERVASIVE_DEV_I2C0 = 68,
	PERVASIVE_DEV_I2C1 = 69,
	PERVASIVE_DEV_UART0 = 72, /* To UART6 = 78 */
	PERVASIVE_DEV_UART1 = 73,
	PERVASIVE_DEV_UART2 = 74,
	PERVASIVE_DEV_UART3 = 75,
	PERVASIVE_DEV_UART4 = 76,
	PERVASIVE_DEV_UART5 = 77,
	PERVASIVE_DEV_UART6 = 78,
	PERVASIVE_DEV_DEBUG_BUS = 85, /* Secure */
	PERVASIVE_DEV_UNK_86 = 86,    /* Secure, goes with MISC_REG_UNK_2F0 */
	PERVASIVE_DEV_DRAM0 = 88,     /* Secure, the 512 MiB of all models */
	PERVASIVE_DEV_DRAM1 = 89,     /* Secure, more of development kits */
	PERVASIVE_DEV_TIMER = 92,     /* All word, long and global timers */
	PERVASIVE_DEV_UNK_93 = 93,    /* Secure, only for development */
	PERVASIVE_DEV_MEMORY = 94,    /* Secure, PERVASIVE_MEMORY_* */
	/* In the reset page only, secure: register access of the two */
	PERVASIVE_DEV_VENEZIA_REGISTERS = 95,
	PERVASIVE_DEV_VIP_REGISTERS = 96,
	/* In the gate page only */
	PERVASIVE_DEV_PLL1_OUTPUTS = 96, /* PERVASIVE_PLL1_OUTPUT_* */
	PERVASIVE_DEV_UNK_97 = 97,	 /* Bits 1:0, both 1 after a reset */
	/* In the reset page only: the cipher in the data path of the eMMC */
	PERVASIVE_DEV_EMMC_CRYPTO = 100,
};

/* Bits of the Venezia gate. Its reset only has bit 0 */
#define PERVASIVE_VENEZIA_CLOCK BIT(0)
#define PERVASIVE_VENEZIA_UNK_1 BIT(1) /* The running cores do not need it */

/* Bits of PERVASIVE_DEV_MEMORY */
#define PERVASIVE_MEMORY_COMPAT_RAM	 BIT(0)
#define PERVASIVE_MEMORY_UNK_1		 BIT(1)
#define PERVASIVE_MEMORY_SCRATCHPAD_128K BIT(2)
#define PERVASIVE_MEMORY_SCRATCHPAD_32K	 BIT(3)
#define PERVASIVE_MEMORY_DEVNULL	 BIT(4)

/*
 * Gate bits of the PLL 1 outputs, all 1 after a reset. Everything that uses an output
 * stops with it. The ARM, Compat and the DRAM take their clock in front of these.
 * Bits 4 and 6 save about 0.3 mA each when they are 0, nothing else is known of them.
 */
#define PERVASIVE_PLL1_OUTPUT_333     BIT(0)
#define PERVASIVE_PLL1_OUTPUT_222     BIT(1)
#define PERVASIVE_PLL1_OUTPUT_GPU_BUS BIT(2) /* CDRAM and 0x1C000000 */
#define PERVASIVE_PLL1_OUTPUT_266     BIT(3)
#define PERVASIVE_PLL1_OUTPUT_UNK_4   BIT(4)
#define PERVASIVE_PLL1_OUTPUT_190     BIT(5)
#define PERVASIVE_PLL1_OUTPUT_UNK_6   BIT(6)
/* Never clear this one: all ARM cores stop, only a power cycle brings them back */
#define PERVASIVE_PLL1_OUTPUT_ARM     BIT(7)

/*
 * Clocks
 */

/*
 * ARM clock = source / divider * (16 - divisor) / 16. Its private timers, watchdogs
 * and global timer count at half of it.
 */
#define PERVASIVE_BASECLK_REG_ARM	  0x000
#define PERVASIVE_BASECLK_ARM_SELECT_MASK GENMASK(3, 0)
/*
 * How fast the divider moves, in steps of 1/16 of the clock and 8 steps for each
 * factor of 2. The source changes at once. Another write during the ramp is lost.
 */
#define PERVASIVE_BASECLK_ARM_RAMP_MASK	  GENMASK(18, 16)
#define PERVASIVE_BASECLK_ARM_UNK_23_19	  GENMASK(23, 19)
/* Values of SELECT. 0, 2 and 11 are the same as 1 */
#define PERVASIVE_BASECLK_ARM_41_625	  1 /* 333 MHz / 8 */
#define PERVASIVE_BASECLK_ARM_83_25	  3 /* 333 MHz / 4 */
#define PERVASIVE_BASECLK_ARM_111	  4 /* 444 MHz / 4 */
#define PERVASIVE_BASECLK_ARM_166_5	  5 /* 333 MHz / 2 */
#define PERVASIVE_BASECLK_ARM_222	  6 /* 444 MHz / 2 */
#define PERVASIVE_BASECLK_ARM_333	  7 /* After a reset */
#define PERVASIVE_BASECLK_ARM_444_L2_HALF 8 /* L2 cache at half the clock */
#define PERVASIVE_BASECLK_ARM_499_5_L2_HALF \
	9 /* PLL 2, hangs with the I cache */
#define PERVASIVE_BASECLK_ARM_333_L2_HALF 10
#define PERVASIVE_BASECLK_ARM_124_875	  12 /* PLL 2 / 4 */
#define PERVASIVE_BASECLK_ARM_249_75	  13 /* PLL 2 / 2 */
#define PERVASIVE_BASECLK_ARM_444	  14
#define PERVASIVE_BASECLK_ARM_499_5	  15 /* PLL 2, hangs with the I cache */
/* Values of RAMP, the time of one step. 6 and 7 are the same as 5 */
#define PERVASIVE_BASECLK_ARM_RAMP_NONE	  0
#define PERVASIVE_BASECLK_ARM_RAMP_SHORT  1 /* Below 4 us */
#define PERVASIVE_BASECLK_ARM_RAMP_6_US	  2
#define PERVASIVE_BASECLK_ARM_RAMP_43_US  3
#define PERVASIVE_BASECLK_ARM_RAMP_344_US 4
#define PERVASIVE_BASECLK_ARM_RAMP_2756_US 5

/* 0 to 8, no ramp. 9 to 15 are the same as 0 */
#define PERVASIVE_BASECLK_REG_ARM_DIVISOR  0x004
#define PERVASIVE_BASECLK_ARM_DIVISOR_MASK GENMASK(3, 0)

/*
 * GPU, one value for the core and one for its memory side. Never write it while the
 * GPU uses the bus, the GPU stays off until a power cycle then.
 */
#define PERVASIVE_BASECLK_REG_GPU	  0x010
#define PERVASIVE_BASECLK_GPU_MEMORY_MASK GENMASK(3, 0) /* Bit 3 not tried */
#define PERVASIVE_BASECLK_GPU_CORE_MASK	  GENMASK(19, 16)
#define PERVASIVE_BASECLK_GPU_41_625	  0 /* 333 MHz / 8 */
#define PERVASIVE_BASECLK_GPU_55_5	  1 /* 222 MHz / 4 */
#define PERVASIVE_BASECLK_GPU_83_25	  2 /* 333 MHz / 4 */
#define PERVASIVE_BASECLK_GPU_111	  3 /* 222 MHz / 2, after a reset */
#define PERVASIVE_BASECLK_GPU_133_2	  4 /* 266.4 MHz / 2 */
#define PERVASIVE_BASECLK_GPU_166_5	  5 /* 333 MHz / 2 */
#define PERVASIVE_BASECLK_GPU_190_29	  6
#define PERVASIVE_BASECLK_GPU_222	  7

/*
 * Venezia, Vip, the main bus and the camera bus: bit 0 picks one of two inputs, bits
 * 2:1 divide it by 8, 4, 2 or 1. All values that are not here are the same as 1.
 */
#define PERVASIVE_BASECLK_REG_VENEZIA	 0x020
#define PERVASIVE_BASECLK_REG_VIP	 0x030
/* Secure, set with a monitor call: the main bus, half of it is the I/O bus */
#define PERVASIVE_BASECLK_REG_MAIN_BUS	 0x040
#define PERVASIVE_BASECLK_MEDIA_MASK	 GENMASK(3, 0)
#define PERVASIVE_BASECLK_MEDIA_41_625	 1 /* 333 MHz / 8, not the main bus */
#define PERVASIVE_BASECLK_MEDIA_55_5	 2 /* 222 MHz / 4 */
#define PERVASIVE_BASECLK_MEDIA_83_25	 3 /* 333 MHz / 4 */
#define PERVASIVE_BASECLK_MEDIA_111	 4 /* 222 MHz / 2 */
#define PERVASIVE_BASECLK_MEDIA_166_5	 5 /* 333 MHz / 2 */
#define PERVASIVE_BASECLK_MEDIA_222	 6 /* The main bus after a reset */
#define PERVASIVE_BASECLK_MEDIA_333	 7 /* Venezia only */
#define PERVASIVE_BASECLK_REG_CAMERA_BUS 0x044
#define PERVASIVE_BASECLK_CAMERA_MASK	 GENMASK(3, 0)
#define PERVASIVE_BASECLK_CAMERA_41_625	 1 /* 333 MHz / 8 */
#define PERVASIVE_BASECLK_CAMERA_66_6	 2 /* 266.4 MHz / 4 */
#define PERVASIVE_BASECLK_CAMERA_83_25	 3 /* 333 MHz / 4 */
#define PERVASIVE_BASECLK_CAMERA_133_2	 4 /* 266.4 MHz / 2 */
#define PERVASIVE_BASECLK_CAMERA_166_5	 5 /* 333 MHz / 2 */
#define PERVASIVE_BASECLK_CAMERA_266_4	 6
#define PERVASIVE_BASECLK_CAMERA_333	 7

/*
 * Switches of the PLLs, bit 0 each. Both PLLs go on while they are bypassed, and are
 * back within 1 us. The DRAM uses PLL 1: hold it first with DRAM_HOLD and run from
 * another memory.
 */
/* 0: all clocks from the PLLs are 37 MHz, behind their dividers. 1 after a reset */
#define PERVASIVE_BASECLK_REG_USE_PLLS	  0x050
/* 1: 37 MHz in the place of all outputs of PLL 1, in front of the dividers */
#define PERVASIVE_BASECLK_REG_PLL1_BYPASS 0x054
/* 1: 37 MHz in the place of the output of PLL 2 */
#define PERVASIVE_BASECLK_REG_PLL2_BYPASS 0x058
/* 1: reads of the DRAM wait. It keeps its data */
#define PERVASIVE_BASECLK_REG_DRAM_HOLD	  0x0D0
/* 1: 37 MHz in the place of the 1332 MHz, in front of the outputs of PLL 1 */
#define PERVASIVE_BASECLK_REG_PLL1_SLOW	  0x0E0
/* 1: PLL 2 gives 37 MHz / 2 */
#define PERVASIVE_BASECLK_REG_PLL2_SLOW	  0x0E4

/* Clock of the sub LCD controller. Clear ENABLE before a change of the others */
#define PERVASIVE_BASECLK_REG_SUB_LCD_DIVIDER  0x060
#define PERVASIVE_BASECLK_SUB_LCD_DIVIDER_MASK GENMASK(3, 0) /* Minus 1 */
#define PERVASIVE_BASECLK_REG_SUB_LCD_SOURCE   0x064
#define PERVASIVE_BASECLK_SUB_LCD_SOURCE_27M   0 /* Through the divider */
#define PERVASIVE_BASECLK_SUB_LCD_SOURCE_DSI0  1 /* Its pixel clock as it is */
#define PERVASIVE_BASECLK_REG_SUB_LCD_ENABLE   0x0A4 /* Bit 0 */

/* Maybe a clock for a pin: bit 1 to turn it on, bit 0 for its source */
#define PERVASIVE_BASECLK_REG_UNK_68 0x068

/* The 24.576 or 22.5792 MHz of the clock generator. I2S and S/PDIF divide by 512 */
#define PERVASIVE_BASECLK_REG_AUDIO	     0x070
#define PERVASIVE_BASECLK_AUDIO_UNK_0	     BIT(0) /* The rate stays */
#define PERVASIVE_BASECLK_AUDIO_HALF	     BIT(1) /* I2S, S/PDIF and codec */
#define PERVASIVE_BASECLK_AUDIO_CODEC_ENABLE BIT(16)

/* Bit 0 each, no clock changes with them. UNK_D4 at 1 saves about 0.3 mA */
#define PERVASIVE_BASECLK_REG_UNK_80 0x080
#define PERVASIVE_BASECLK_REG_UNK_88 0x088
#define PERVASIVE_BASECLK_REG_UNK_A8 0x0A8
#define PERVASIVE_BASECLK_REG_UNK_D4 0x0D4

/* Bus clock of all SDIF hosts and of SPI 1 and 2 */
#define PERVASIVE_BASECLK_REG_SDIF_SPI	   0x084
#define PERVASIVE_BASECLK_SDIF_SPI_48M	   0
#define PERVASIVE_BASECLK_SDIF_SPI_47_571M 1 /* 190.29 MHz / 4 */

/* All secure */
#define PERVASIVE_BASECLK_REG_DRAM0	   0x090
#define PERVASIVE_BASECLK_REG_DRAM1	   0x094 /* Development kits */
#define PERVASIVE_BASECLK_REG_ALLEGREX	   0x0A0 /* Enable */
#define PERVASIVE_BASECLK_REG_ALLEGREX_BUS 0x0C0 /* Enable */
/* Set with a monitor call. Half of the clock is for the GPU bus and the CDRAM */
#define PERVASIVE_BASECLK_REG_COMPAT	   0x0C4
#define PERVASIVE_BASECLK_COMPAT_333	   0
#define PERVASIVE_BASECLK_COMPAT_166_5	   1
#define PERVASIVE_BASECLK_COMPAT_222	   2
#define PERVASIVE_BASECLK_REG_UNK_1E0	   0x1E0 /* Of Allegrex and the GPU */

/*
 * Interface clock of the memory card. The card gets it divided once more in the 1 bit
 * mode, see pervasive_msif_set_clock(). SELECT 3 is the same as 0 without FAST.
 */
#define PERVASIVE_BASECLK_REG_MSIF	  0x0B0
#define PERVASIVE_BASECLK_MSIF_CLOCK_MASK GENMASK(1, 0)
/* Without FAST: 48 MHz / 4, / 2, / 1. With it: 37 MHz / 2, 37 MHz, 222 MHz / 4 */
#define PERVASIVE_BASECLK_MSIF_FAST	  BIT(16)

/* CEC clock of the HDMI chip */
#define PERVASIVE_BASECLK_REG_CEC   0x1D0
#define PERVASIVE_BASECLK_CEC_MASK  GENMASK(1, 0)
#define PERVASIVE_BASECLK_CEC_OFF   0
#define PERVASIVE_BASECLK_CEC_6_75M 1 /* 27 MHz / 4 */
#define PERVASIVE_BASECLK_CEC_13_5M 2
#define PERVASIVE_BASECLK_CEC_27M   3

/* DMAC5 with its AES and random numbers. All other values are the same as 1 */
#define PERVASIVE_BASECLK_REG_DMAC5    0x1F0
#define PERVASIVE_BASECLK_DMAC5_MASK   GENMASK(2, 0)
#define PERVASIVE_BASECLK_DMAC5_41_625 1 /* 333 MHz / 8 */
#define PERVASIVE_BASECLK_DMAC5_83_25  2 /* 333 MHz / 4 */
#define PERVASIVE_BASECLK_DMAC5_133_2  3 /* 266.4 MHz / 2 */
#define PERVASIVE_BASECLK_DMAC5_166_5  4 /* 333 MHz / 2 */

/* Processors of the sample rate converters. 3 is the same as 0 */
#define PERVASIVE_BASECLK_REG_SRC   0x210
#define PERVASIVE_BASECLK_SRC_MASK  GENMASK(1, 0)
#define PERVASIVE_BASECLK_SRC_83_25 0 /* 333 MHz / 4 */
#define PERVASIVE_BASECLK_SRC_133_2 1 /* 266.4 MHz / 2 */
#define PERVASIVE_BASECLK_SRC_166_5 2 /* 333 MHz / 2 */

#define PERVASIVE_BASECLK_REG_SYS_CLOCK	   0x214
#define PERVASIVE_BASECLK_SYS_CLOCK_222	   0
#define PERVASIVE_BASECLK_SYS_CLOCK_190_29 1

/*
 * Pixel clock of a DSI port, 0x180 for port 0 and 0x100 for port 1:
 *
 *   27 MHz --+-- PLL A --+-- PLL B -- / 4 --+-- / 2: link clock
 *            |           |                  |
 *            +-----------+                  +-- / 4, 5, 6 or 7.5: pixel clock
 *
 *   PLL = input * N * K / (M * P), its oscillator is input * N * K * D / M
 *
 * The lines, frames and packets of the port follow the link clock. The pixel clock
 * is only for the timers and the sub LCD.
 */
#define PERVASIVE_BASECLK_REG_DSI(port)	       (0x180 - (port) * 0x80)
/* 1 in bit 0 of these three holds the part in reset */
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_A_RESET  0x00
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_B_RESET  0x04
#define PERVASIVE_PIXEL_CLOCK_REG_OUTPUT_RESET 0x08
/* 1 in bit 0 of these puts the input of the part in the place of its output */
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_A_BYPASS 0x10
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_B_BYPASS 0x14
/* Both clocks are 27 MHz, whatever the other registers are */
#define PERVASIVE_PIXEL_CLOCK_REG_BYPASS       0x18
/* Divider from PLL B / 4 to the pixel clock, bits 3:2 do nothing */
#define PERVASIVE_PIXEL_CLOCK_REG_DIVIDER      0x20
#define PERVASIVE_PIXEL_CLOCK_DIVIDER_MASK     GENMASK(1, 0)
#define PERVASIVE_PIXEL_CLOCK_DIVIDER_4	       0
#define PERVASIVE_PIXEL_CLOCK_DIVIDER_5	       1
#define PERVASIVE_PIXEL_CLOCK_DIVIDER_6	       2
#define PERVASIVE_PIXEL_CLOCK_DIVIDER_7_5      3
#define PERVASIVE_PIXEL_CLOCK_REG_INPUT	       0x24
/* PLL B has no input and goes on at about 90 MHz */
#define PERVASIVE_PIXEL_CLOCK_INPUT_NONE       BIT(0)
/* PLL B comes after PLL A, else it takes the 27 MHz */
#define PERVASIVE_PIXEL_CLOCK_INPUT_PLL_A      BIT(4)
#define PERVASIVE_PIXEL_CLOCK_INPUT_UNK_26_24  GENMASK(26, 24)
/* Word n of the PLLs, 0 to 3 */
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_A(n)     (0x30 + 4 * (n))
#define PERVASIVE_PIXEL_CLOCK_REG_PLL_B(n)     (0x40 + 4 * (n))
#define PERVASIVE_PLL_WORD0_N_MASK	       GENMASK(6, 0)   /* Minus 1 */
#define PERVASIVE_PLL_WORD0_K_MASK	       GENMASK(10, 8)  /* PLL_FACTOR */
#define PERVASIVE_PLL_WORD0_M_MASK	       GENMASK(22, 16) /* Minus 1 */
#define PERVASIVE_PLL_WORD0_UNK_27_24	       GENMASK(27, 24)
#define PERVASIVE_PLL_WORD1_D_MASK	       GENMASK(2, 0)  /* PLL_FACTOR */
#define PERVASIVE_PLL_WORD1_P_MASK	       GENMASK(11, 8) /* Minus 1 */
/*
 * K and D: 0 to 7 are 1, 2, 3, 4, 5, 6, 8, 10. The oscillator, input * N * K * D / M,
 * reaches about 89 to 3140 MHz.
 */
#define PERVASIVE_PLL_FACTOR_1		       0
#define PERVASIVE_PLL_FACTOR_2		       1
#define PERVASIVE_PLL_FACTOR_3		       2
#define PERVASIVE_PLL_FACTOR_4		       3
#define PERVASIVE_PLL_FACTOR_5		       4
#define PERVASIVE_PLL_FACTOR_6		       5
#define PERVASIVE_PLL_FACTOR_8		       6
#define PERVASIVE_PLL_FACTOR_10		       7
/*
 * How the loop of the PLL works, the frequency stays. GAIN is how hard it reacts, too much
 * and the output swings or never gets steady. It is not a plain number, 0 is the least and
 * of its bits the lowest ones do the most. DAMPING is against swings, with 0 they are slow
 * and long, with too much the clock never gets steady. LOCK has to be 3. The four below are
 * for a small to a big N * K * D.
 */
#define PERVASIVE_PLL_WORD2_UNK_2_0	 GENMASK(2, 0) /* 1, no effect found */
#define PERVASIVE_PLL_WORD2_LOCK_MASK	 GENMASK(9, 8)
#define PERVASIVE_PLL_WORD2_DAMPING_MASK GENMASK(20, 16)
#define PERVASIVE_PLL_WORD2_GAIN_MASK	 GENMASK(28, 24)
#define PERVASIVE_PLL_WORD2_SETTLE_0	 0x04180301
#define PERVASIVE_PLL_WORD2_SETTLE_1	 0x08100301
#define PERVASIVE_PLL_WORD2_SETTLE_2	 0x10000301
#define PERVASIVE_PLL_WORD2_SETTLE_3	 0x10180301
/* Word 3 is 0. With 1 or 3 in OPEN_LOOP the PLL ignores N, OPEN_RATE is for 3 */
#define PERVASIVE_PLL_WORD3_OPEN_RATE_MASK GENMASK(2, 0)
#define PERVASIVE_PLL_WORD3_OPEN_LOOP_MASK GENMASK(9, 8)

/* Baud clock of UART n, the baud rate is source / (16 * divider) */
#define PERVASIVE_UART_CLOCK_REG(n)	    (4 * (n))
#define PERVASIVE_UART_CLOCK_DIVIDER_MASK   GENMASK(15, 0)
#define PERVASIVE_UART_CLOCK_SOURCE_MASK    GENMASK(17, 16)
#define PERVASIVE_UART_CLOCK_SOURCE_NONE    0
#define PERVASIVE_UART_CLOCK_SOURCE_48M	    1
#define PERVASIVE_UART_CLOCK_SOURCE_190_29M 2 /* 3 is the same */

/*
 * Voltages the chip needs at each operating point, read only and from the factory.
 * The syscon takes 0x8A - value, in steps of 10 mV. Not the same on every chip.
 */
#define PERVASIVE_VID_REG_ARM(n)    (0x00 + 4 * (n)) /* 6 words */
#define PERVASIVE_VID_REG_GPU(n)    (0x40 + 4 * (n)) /* 4 words */
#define PERVASIVE_VID_REG_UNK_60(n) (0x60 + 4 * (n)) /* 4 words */
#define PERVASIVE_VID_REG_BUS(n)    (0xA0 + 4 * (n)) /* 4 words */

/*
 * Mailbox between the ARM and Venezia or Vip. A write sets bits, the other side clears
 * them with a write of 1.
 */
/* Set by Venezia, 16 words. Word n is interrupt 80 + n of the ARM */
#define PERVASIVE_MAILBOX_REG_TO_ARM(n)	      (0x010 + 4 * (n))
#define PERVASIVE_MAILBOX_TO_ARM_INTERRUPT(n) (80 + (n))
/* Set by the ARM, 16 words */
#define PERVASIVE_MAILBOX_REG_TO_VENEZIA(n)   (0x110 + 4 * (n))
/* Set by the ARM, interrupt 1 of Vip core n */
#define PERVASIVE_MAILBOX_REG_TO_VIP(n)	      (0x150 + 4 * (n))

/*
 * Misc, settings of many blocks
 */

/* Read only. The bits at the top say which DRAM is there */
#define PERVASIVE_MISC_REG_SOC_REVISION		   0x000
#define PERVASIVE_MISC_SOC_REVISION_OLD_MINOR_MASK GENMASK(3, 0)
#define PERVASIVE_MISC_SOC_REVISION_OLD_MAJOR_MASK GENMASK(7, 4)
#define PERVASIVE_MISC_SOC_REVISION_MASK	   GENMASK(16, 8)
#define PERVASIVE_MISC_SOC_REVISION_DRAM_1_BANK	   BIT(28)
#define PERVASIVE_MISC_SOC_REVISION_DRAM_4_BANKS   BIT(29) /* Else 2 */
#define PERVASIVE_MISC_SOC_REVISION_NO_DRAM1	   BIT(31)
/* Read only */
#define PERVASIVE_MISC_REG_DEFECTS		   0x004
#define PERVASIVE_MISC_DEFECTS_L2_CACHE		   BIT(1)

#define PERVASIVE_MISC_REG_UNK_10 0x010 /* Bit 0 */
#define PERVASIVE_MISC_REG_UNK_20 0x020 /* Bits 31 and 5:0 */

/*
 * For blocks with their own supply, bit 0 of each. ISOLATE is 1 while a block has no
 * power. After the power is on and with the block in reset: write 0 to ISOLATE, 1 to
 * BUS_IDLE, wait until that reads 0, wait for the bit in BUS_IDLE_DONE and clear it.
 * The supply is switched by the syscon.
 */
#define PERVASIVE_MISC_REG_ISOLATE(domain)  (0x030 + 4 * (domain))
#define PERVASIVE_MISC_REG_BUS_IDLE(domain) (0x050 + 4 * (domain))
/* One bit per domain, write 1 to clear and read it back until it is 0 */
#define PERVASIVE_MISC_REG_BUS_IDLE_DONE    0x0C0
#define PERVASIVE_POWER_DOMAIN_ARM	    0 /* Secure, never isolate it */
#define PERVASIVE_POWER_DOMAIN_GPU	    1
#define PERVASIVE_POWER_DOMAIN_MEDIA	    2 /* Venezia and Vip */
#define PERVASIVE_POWER_DOMAIN_COMPAT_RAM   3 /* Secure */
#define PERVASIVE_POWER_DOMAIN_REGBUS	    4 /* Secure */
/* Likely the same for the pins of the DRAM, secure. Never isolate number 0 */
#define PERVASIVE_MISC_REG_ISOLATE_DRAM(n)  (0x044 + 4 * (n))
#define PERVASIVE_MISC_REG_UNK_4C	    0x04C /* Secure, bit 0 */

/*
 * Which controller of the bus has the PHY, for the 3 buses: 0 the hosts, 1 the device
 * controller. 2 and 3 are the same as 1.
 */
#define PERVASIVE_MISC_REG_USB_MODE(port) (0x084 + 4 * (port))
#define PERVASIVE_MISC_USB_MODE_MASK	  GENMASK(1, 0)

#define PERVASIVE_MISC_REG_UNK_A0    0x0A0 /* Bit 0 */
/* Who may use these pages, set with monitor calls 0x104 and 0x105 */
#define PERVASIVE_MISC_REG_ACCESS_B0 0x0B0 /* 19 bits */
#define PERVASIVE_MISC_REG_ACCESS_B4 0x0B4 /* Secure, 8 bits */
#define PERVASIVE_MISC_REG_UNK_C4    0x0C4 /* Secure, bit 0, of REGBUS */
#define PERVASIVE_MISC_REG_UNK_D0    0x0D0 /* Bit 0 */
/*
 * Over-current input of the USB port, bit 0. With 1 the EHCI and OHCI hosts report it and
 * turn the power bit of their port off. 0 after a reset.
 */
#define PERVASIVE_MISC_REG_USB_OVER_CURRENT(port) (0x0E0 + 4 * (port))

/*
 * The way of the input signals of a SDIF host, for the 4 ports, on SoC revision 0. DIRECT
 * takes a shorter one, all other values are the same. Replies are only right up to a card
 * clock of 43 MHz then, and the sectors of the eMMC come as they are on the chip, where
 * they are encrypted. Never write to the eMMC with DIRECT.
 * The other bits of the word can be written, no effect found.
 */
#define PERVASIVE_MISC_REG_SDIF_CONFIG(port) (0x110 + 4 * (port))
#define PERVASIVE_SDIF_CONFIG_MASK	     GENMASK(14, 8)
#define PERVASIVE_SDIF_CONFIG_DIRECT	     (7 << 8)
/* 1 << port: the pins are at 1.8 V, else 3.3 V. Bit 8 can be written too */
#define PERVASIVE_MISC_REG_SDIF_VOLTAGE	     0x124

/* The first bus error in these pages, see bus_error.h */
#define PERVASIVE_MISC_REG_SECURE_BUS_ERROR_ATTRIBUTE 0x130
#define PERVASIVE_MISC_REG_SECURE_BUS_ERROR_ADDRESS   0x134
#define PERVASIVE_MISC_REG_BUS_ERROR_ATTRIBUTE	      0x138
#define PERVASIVE_MISC_REG_BUS_ERROR_ADDRESS	      0x13C

/* 1 stops the pixel clock, the lines and the packets. The registers stay */
#define PERVASIVE_MISC_REG_DSI_CONTROL(port) (0x140 + 8 * (port))
#define PERVASIVE_MISC_DSI_CONTROL_STOP	     BIT(0)
#define PERVASIVE_MISC_REG_CAMERA_CONTROL    0x144 /* Bit 0, 1 after a reset */

/*
 * USB PHY of the 3 buses. With TUNE_ENABLE the TUNE field is used. As a host it breaks
 * the high speed link with 2 to 15 on bus 2 and 6 to 15 on bus 0. NOT_READY only counts
 * when the port starts. The UNK bits change nothing that can be seen, but for UNK_15.
 */
#define PERVASIVE_MISC_REG_USB_PHY_CONFIG0(port) (0x150 + 4 * (port))
#define PERVASIVE_USB_PHY_CONFIG0_TUNE_MASK	 GENMASK(4, 0)
#define PERVASIVE_USB_PHY_CONFIG0_UNK_30_5	 GENMASK(30, 5)
#define PERVASIVE_USB_PHY_CONFIG0_TUNE_ENABLE	 BIT(31)
#define PERVASIVE_MISC_REG_USB_PHY_CONFIG1(port) (0x15C + 4 * (port))
#define PERVASIVE_USB_PHY_CONFIG1_MASK		 GENMASK(15, 0)
#define PERVASIVE_USB_PHY_CONFIG1_NOT_READY  BIT(7) /* It never gets ready */
/* With it bus 2 also connects with 4 in TUNE */
#define PERVASIVE_USB_PHY_CONFIG1_UNK_15     BIT(15)
/*
 * Length of a USB frame of the EHCI hosts, like FLADJ of the EHCI specification: 8 micro
 * frames have 59488 + 16 * n bit times, 60000 with 0x20, the value after a reset. The order
 * is bus 0, 2, 1. A write counts at once.
 */
#define PERVASIVE_MISC_REG_USB0_FRAME_LENGTH 0x170
#define PERVASIVE_MISC_REG_USB2_FRAME_LENGTH 0x174
#define PERVASIVE_MISC_REG_USB1_FRAME_LENGTH 0x178
#define PERVASIVE_MISC_USB_FRAME_LENGTH_MASK GENMASK(5, 0)
/* 2 bits per bus, PERVASIVE_USB_PORT_CONTROL_* */
#define PERVASIVE_MISC_REG_USB_PORT_CONTROL  0x17C
#define PERVASIVE_MISC_USB_PORT_CONTROL_MASK(port) (3U << (2 * (port)))

#define PERVASIVE_MISC_REG_UNK_180    0x180 /* 0x10 or 0x1030, by the board */
#define PERVASIVE_MISC_REG_UNK_184    0x184 /* 8 bits */
/* 1 while the motion sensor has no power. 1 after a reset */
#define PERVASIVE_MISC_REG_MOTION_OFF 0x188
/* Pull-downs of UART 5, bit 1 for CTS or RTS and bit 0 for TX or RX */
#define PERVASIVE_MISC_REG_UART5_PULL_DOWN_CTS_TX 0x18C
#define PERVASIVE_MISC_REG_UART5_PULL_DOWN_RTS_RX 0x1AC
/* 1 when the I2S ports are in use */
#define PERVASIVE_MISC_REG_AUDIO_ON		  0x190
/* 1 while the game card slot has no power. 1 after a reset */
#define PERVASIVE_MISC_REG_GAME_CARD_OFF	  0x194
#define PERVASIVE_MISC_REG_UNK_198		  0x198 /* Bit 0 */

/* Shorter register reads. If it is safe to leave them on is not known */
#define PERVASIVE_MISC_REG_FAST_READ_PERVASIVE	 0x200
#define PERVASIVE_MISC_FAST_READ_PERVASIVE_UNK_0 BIT(0)
/* The pages 0xE3100000 to 0xE310FFFF, 3 clocks of the I/O bus less */
#define PERVASIVE_MISC_FAST_READ_PERVASIVE_ON	 BIT(1)
#define PERVASIVE_MISC_REG_FAST_READ_DMAC	 0x280
#define PERVASIVE_MISC_FAST_READ_DMAC4		 BIT(0) /* 2 I/O bus clocks */
#define PERVASIVE_MISC_FAST_READ_DMAC5		 BIT(1) /* 2 of its clocks */
#define PERVASIVE_MISC_FAST_READ_UNK_2		 BIT(2) /* Likely DMAC6 */
#define PERVASIVE_MISC_FAST_READ_DMAC0_1	 BIT(3) /* 1 I/O bus clock */
#define PERVASIVE_MISC_FAST_READ_DMAC2_3	 BIT(4) /* 1 I/O bus clock */

#define PERVASIVE_MISC_REG_UNK_210 0x210 /* Bit 0 */
#define PERVASIVE_MISC_REG_UNK_214 0x214 /* Bit 0 */
#define PERVASIVE_MISC_REG_UNK_220 0x220 /* Bit 0 */
#define PERVASIVE_MISC_REG_UNK_224 0x224 /* Bit 0 */
#define PERVASIVE_MISC_REG_UNK_228 0x228 /* 16 bits */
#define PERVASIVE_MISC_REG_UNK_22C 0x22C /* Bits 1:0 */
#define PERVASIVE_MISC_REG_UNK_230 0x230 /* Bits 2:0 */
#define PERVASIVE_MISC_REG_UNK_240 0x240 /* Bits 1:0 */
#define PERVASIVE_MISC_REG_UNK_260 0x260 /* 8 bits */
#define PERVASIVE_MISC_REG_UNK_270 0x270 /* Bits 1:0 */
#define PERVASIVE_MISC_REG_UNK_274 0x274 /* Bits 1:0 */
#define PERVASIVE_MISC_REG_UNK_284 0x284 /* Bit 0 */
/* All secure, bit 0 each */
#define PERVASIVE_MISC_REG_UNK_2F0 0x2F0 /* 0 after device 86 is out of reset */
#define PERVASIVE_MISC_REG_UNK_2F4 0x2F4 /* Hangs with 1 */
#define PERVASIVE_MISC_REG_UNK_2F8 0x2F8 /* Of COMPAT_RAM, stops the GPU */
#define PERVASIVE_MISC_REG_ALLEGREX_OFF	    0x2FC /* 1 while it is in reset */
/* Read only. The first two are not the same on every console */
#define PERVASIVE_MISC_REG_UNK_300	    0x300
#define PERVASIVE_MISC_REG_UNK_304	    0x304
#define PERVASIVE_MISC_REG_UNK_308	    0x308 /* 0x9C421841 */
/*
 * Bus mode of the SDIF hosts, only for SoC revision 1. From the normal world it reads 0
 * and keeps nothing on the consoles we have.
 */
#define PERVASIVE_MISC_REG_SDIF_MODE	    0x310
#define PERVASIVE_MISC_SDIF_MODE_MASK(port) (7U << (8 * (port)))

/*
 * Pervasive2
 */

/*
 * Vip, the video decoder. These answer only while its power, gate and reset allow it.
 */
/* Address of its program, seen by it at 0 and 0x00800000. Works at once */
#define PERVASIVE2_REG_VIP_PROGRAM	   0x100
#define PERVASIVE2_VIP_PROGRAM_MASK	   GENMASK(31, 17)
/* The tiled windows for its pictures, as the ones of the IFTU at 0xF60 */
#define PERVASIVE2_REG_VIP_WINDOW1_PAGE	   0x110
#define PERVASIVE2_REG_VIP_WINDOW0_PAGE	   0x114
#define PERVASIVE2_REG_VIP_WINDOW1_CONTROL 0x118
#define PERVASIVE2_REG_VIP_WINDOW0_CONTROL 0x11C
#define PERVASIVE2_REG_VIP_WINDOW_DEFAULT  0x120
#define PERVASIVE2_REG_VIP_UNK_124	   0x124 /* Bit 0 */

/*
 * Which memory Vip and Venezia may use: 8 ranges of a start and an end, in steps of
 * 256 KiB. The end is not part of it. An access that is not allowed goes to the
 * address in REDIRECT instead.
 */
#define PERVASIVE2_REG_VIP_REDIRECT	      0x200
#define PERVASIVE2_REG_VIP_RANGE_START(n)     (0x204 + 8 * (n))
#define PERVASIVE2_REG_VIP_RANGE_END(n)	      (0x208 + 8 * (n))
#define PERVASIVE2_REG_VIP_RANGE_MODE	      0x244
#define PERVASIVE2_REG_VENEZIA_REDIRECT	      0x300
#define PERVASIVE2_REG_VENEZIA_RANGE_START(n) (0x304 + 8 * (n))
#define PERVASIVE2_REG_VENEZIA_RANGE_END(n)   (0x308 + 8 * (n))
#define PERVASIVE2_REG_VENEZIA_RANGE_MODE     0x344
#define PERVASIVE2_RANGE_MASK		      GENMASK(31, 18)
#define PERVASIVE2_RANGE_MODE_BLOCK	      0 /* The ranges are blocked */
#define PERVASIVE2_RANGE_MODE_ALLOW    1 /* Only the ranges are allowed */
/* The last access that was blocked. n is a part of Vip */
#define PERVASIVE2_REG_VIP_BLOCKED(n)  (0x248 + 12 * (n))
#define PERVASIVE2_VIP_BAP	       0
#define PERVASIVE2_VIP_VDPD	       1
#define PERVASIVE2_VIP_VDPM	       2
#define PERVASIVE2_REG_VENEZIA_BLOCKED 0x348
/* Words of the two */
#define PERVASIVE2_BLOCKED_STATUS      0x0 /* Bit 0, write 0 to clear */
#define PERVASIVE2_BLOCKED_COMMAND     0x4 /* BUS_ERROR_COMMAND_* */
#define PERVASIVE2_BLOCKED_ADDRESS     0x8

/*
 * Where the areas of Venezia are in memory. It takes these words when it starts, a
 * later write has no effect until then.
 */
/* 8 MiB at 0x00800000, its program */
#define PERVASIVE2_REG_VENEZIA_PROGRAM	  0x380
#define PERVASIVE2_VENEZIA_PROGRAM_MASK	  GENMASK(31, 23)
/* 4 areas of 32 MiB at 0x10000000 + n * 0x02000000 */
#define PERVASIVE2_REG_VENEZIA_AREA_10(n) (0x390 + 4 * (n))
#define PERVASIVE2_VENEZIA_AREA_10_MASK	  GENMASK(31, 25)
/* 4 areas of 128 MiB at 0xC0000000 + n * 0x08000000, through its L2 cache */
#define PERVASIVE2_REG_VENEZIA_AREA_C0(n) (0x3A0 + 4 * (n))
#define PERVASIVE2_VENEZIA_AREA_C0_MASK	  GENMASK(31, 27)
/* 4 areas of 32 MiB at 0xF0000000 + n * 0x02000000 */
#define PERVASIVE2_REG_VENEZIA_AREA_F0(n) (0x3B0 + 4 * (n))
#define PERVASIVE2_VENEZIA_AREA_F0_MASK	  GENMASK(31, 25)
/* 256 KiB at 0x00040000, with the first instruction of all cores */
#define PERVASIVE2_REG_VENEZIA_BOOT	  0x400
#define PERVASIVE2_VENEZIA_BOOT_MASK	  GENMASK(31, 18)

#define PERVASIVE2_REG_UNK_B00		0xB00 /* Bits 17:16 and 7:0 */
#define PERVASIVE2_REG_UNK_B04		0xB04 /* 32 bits */
#define PERVASIVE2_REG_UNK_B08		0xB08 /* 32 bits */
#define PERVASIVE2_REG_UNK_B0C		0xB0C /* Bits 1:0 */
/*
 * A 16 bit counter with the I/O bus clock, from 0 to END and again. It raises no
 * interrupt of the ARM, what it is for is not known.
 */
#define PERVASIVE2_REG_COUNTER_CONTROL	0xB20
#define PERVASIVE2_COUNTER_CONTROL_RUN	GENMASK(1, 0) /* Both needed */
#define PERVASIVE2_REG_COUNTER_END	0xB24
#define PERVASIVE2_COUNTER_END_MASK	GENMASK(15, 0)
#define PERVASIVE2_REG_COUNTER_STATUS	0xB28
#define PERVASIVE2_COUNTER_STATUS_ENDED BIT(16) /* Stays 1 */
#define PERVASIVE2_REG_COUNTER_VALUE	0xB2C
#define PERVASIVE2_REG_UNK_B40		0xB40 /* Bit 0 */

/* What the ARM sees at address 0 */
#define PERVASIVE2_REG_ARM_ALIAS	0xC00
#define PERVASIVE2_ARM_ALIAS_SCRATCHPAD 0 /* 0x1F000000 */
#define PERVASIVE2_ARM_ALIAS_DRAM	1 /* 0x40000000 */

/*
 * The first bus error of each target, see bus_error.h. A write of 0 to the attribute
 * clears it. An error that stays keeps Venezia from starting.
 */
#define PERVASIVE2_REG_BUS_ERROR_ADDRESS(target)   (0xD04 + 0x10 * (target))
#define PERVASIVE2_REG_BUS_ERROR_ATTRIBUTE(target) (0xD08 + 0x10 * (target))
#define PERVASIVE2_REG_SECURE_BUS_ERROR_ADDRESS(target) \
	(0xD44 + 0x10 * (target))
#define PERVASIVE2_REG_SECURE_BUS_ERROR_ATTRIBUTE(target) \
	(0xD48 + 0x10 * (target))
#define PERVASIVE2_BUS_ERROR_SCRATCHPAD_128K	 0
#define PERVASIVE2_BUS_ERROR_SCRATCHPAD_32K	 1
#define PERVASIVE2_BUS_ERROR_COMPAT_RAM		 2
#define PERVASIVE2_BUS_ERROR_PERVASIVE2		 3
/* One bit for each block that has an error, read only. Two words and the buses */
#define PERVASIVE2_REG_BUS_ERROR_TARGETS0	 0xD80
#define PERVASIVE2_BUS_ERROR_TARGETS0_PERVASIVE2 BIT(21)
#define PERVASIVE2_REG_BUS_ERROR_TARGETS1	 0xD90
#define PERVASIVE2_REG_BUS_ERROR_BUSES		 0xD94
#define PERVASIVE2_REG_SECURE_BUS_ERROR_TARGETS0 0xDC0
#define PERVASIVE2_REG_SECURE_BUS_ERROR_TARGETS1 0xDD0
#define PERVASIVE2_REG_SECURE_BUS_ERROR_BUSES	 0xDD4

/*
 * Interrupts that go to Venezia, bit n of word k is interrupt 32 * k + n of the ARM.
 * They are interrupt 15 of all its cores. 80 to 95 are the 16 TO_VENEZIA words.
 */
#define PERVASIVE2_REG_VENEZIA_INTERRUPTS(k)  (0xE00 + 4 * (k))
#define PERVASIVE2_REG_UNK_E40		      0xE40 /* Bits 1:0 */
#define PERVASIVE2_REG_UNK_E44		      0xE44 /* Bit 0 */
/* A change of bit n from 0 to 1 is a debug exception of core n, 8 cores */
#define PERVASIVE2_REG_VENEZIA_DEBUG_REQUEST  0xF00
#define PERVASIVE2_VENEZIA_DEBUG_REQUEST_MASK GENMASK(7, 0)
#define PERVASIVE2_REG_UNK_F20		      0xF20 /* Bit 0 */

/*
 * USB PHY and VBUS of the 3 buses, and the card detect pin of the memory card. A 1 in
 * a MASK word turns the interrupt off. A write of 1 clears an INTERRUPT bit. The lines are
 * in interrupts.h.
 */
#define PERVASIVE2_REG_USB_PHY_READY	       0xF30 /* 1 << port */
#define PERVASIVE2_REG_USB_PHY_INTERRUPT       0xF34 /* 1 << port */
#define PERVASIVE2_REG_USB_PHY_INTERRUPT_MASK  0xF38 /* 1 << port */
#define PERVASIVE2_REG_MSIF_CARD_INSERT	       0xF40 /* Bit 0 */
#define PERVASIVE2_REG_MSIF_INTERRUPT	       0xF44 /* PERVASIVE_MSIF_CARD_* */
#define PERVASIVE2_REG_MSIF_INTERRUPT_MASK     0xF48 /* The same bits */
#define PERVASIVE2_REG_MSIF_DEBOUNCE	       0xF4C /* 0x1500 after a reset */
#define PERVASIVE2_REG_USB_VBUS		       0xF50 /* 1 << port */
#define PERVASIVE2_REG_USB_VBUS_INTERRUPT      0xF54
#define PERVASIVE2_REG_USB_VBUS_INTERRUPT_MASK 0xF58 /* The same bits */
#define PERVASIVE2_USB_VBUS_ON(port)	       BIT(4 * (port))
#define PERVASIVE2_USB_VBUS_OFF(port)	       BIT(4 * (port) + 1)
#define PERVASIVE2_REG_USB_VBUS_DEBOUNCE       0xF5C /* 0x2400 after a reset */
/* How long the pin has to be steady, in 12 clocks of the I/O bus. 0 is 65536 */
#define PERVASIVE2_DEBOUNCE_TIME_MASK	       GENMASK(15, 0)
/* A change from 0 to 1 starts the detection again */
#define PERVASIVE2_DEBOUNCE_RESTART	       BIT(31)

/*
 * Tiled windows of the IFTUs for the two DECODER pixel formats, 32 MiB each. A source
 * address in a window goes to its page with the bits in another order:
 *
 *   source address   7:0  15  19:16  24:20  14:8
 *   offset in page   7:0   8  12:9   17:13  24:18
 *
 * and bit 12 of the offset is inverted if bit 8 of the address is 1. All other
 * addresses go to WINDOW_DEFAULT, also when both pages are less than 32 MiB apart.
 */
#define PERVASIVE2_REG_IFTU_WINDOW1_PAGE      0xF60 /* At 0x20000000 */
#define PERVASIVE2_REG_IFTU_WINDOW0_PAGE      0xF64 /* At 0 */
#define PERVASIVE2_WINDOW_PAGE_MASK	      GENMASK(31, 20)
#define PERVASIVE2_REG_IFTU_WINDOW1_CONTROL   0xF68
/*
 * Offset bits of the address bits 20 to 24: 0 is 13 14 15 16 17, 1 is 14 15 13 16 17,
 * 2 is 15 16 13 14 17, 3 is 16 17 13 14 15
 */
#define PERVASIVE2_WINDOW1_CONTROL_ORDER_MASK GENMASK(1, 0)
#define PERVASIVE2_WINDOW1_CONTROL_UNK_16     BIT(16)
#define PERVASIVE2_REG_IFTU_WINDOW0_CONTROL   0xF6C
#define PERVASIVE2_WINDOW0_CONTROL_UNK_2_0    GENMASK(2, 0)
#define PERVASIVE2_WINDOW0_CONTROL_INVERT_13  BIT(16) /* And not bit 12 */
#define PERVASIVE2_REG_IFTU_WINDOW_DEFAULT    0xF70
#define PERVASIVE2_REG_UNK_F74		      0xF74 /* Bit 0 */

/*
 * How fast the USB hosts move data, bits 2:0 of the field for a bus. A bit at 1 makes
 * them faster, 3 after a reset. Only bus 2 was measured.
 */
#define PERVASIVE2_REG_USB_HOST_SPEED	     0xF80
#define PERVASIVE2_USB_HOST_SPEED_MASK(port) (0xFU << (4 * (port)))

#define PERVASIVE2_REG_UNK_FA0 0xFA0 /* 32 bits */
#define PERVASIVE2_REG_UNK_FB0 0xFB0 /* 32 bits */
/* Who may use this page, 18 bits, set with monitor call 0x106 */
#define PERVASIVE2_REG_ACCESS  0xFC0

/* The SoC revision is in these bits of pervasive_get_soc_revision() */
#define PERVASIVE_SOC_REVISION_MASK 0x1FF00
#define PERVASIVE_SOC_REVISION_0    0x00000
#define PERVASIVE_SOC_REVISION_1    0x00100

/* Clock gate and reset bits of a USB bus, see usb_phy.h */
#define PERVASIVE_USB_HOST   BIT(0) /* The host controller */
#define PERVASIVE_USB_DEVICE BIT(1) /* The device controller */
#define PERVASIVE_USB_PHY    BIT(3) /* The PHY both controllers share */
#define PERVASIVE_USB_ALL \
	(PERVASIVE_USB_HOST | PERVASIVE_USB_DEVICE | PERVASIVE_USB_PHY)

/* What pervasive_usb_set_mode() takes: which controller drives the PHY */
#define PERVASIVE_USB_MODE_HOST	  0
#define PERVASIVE_USB_MODE_DEVICE 1

/*
 * What pervasive_usb_set_port_control() takes. Parked powers the PHY down:
 * its ready bit drops and a connected device sees the bus go away.
 */
#define PERVASIVE_USB_PORT_CONTROL_ON	  0 /* A controller uses the bus */
#define PERVASIVE_USB_PORT_CONTROL_PARKED 2

/*
 * What pervasive_msif_set_clock() takes: the clock for one memory card bus
 * mode and PERVASIVE_MSIF_CLOCK_FAST. The clocks are 12, 24 and 48 MHz
 * without it. With it they are 18.5, 37 and 55.5 MHz, less the spread
 * spectrum of the 37 MHz clock the SoC gets, which its CPU clock comes from
 * too. The bus modes use it for their full rate.
 */
#define PERVASIVE_MSIF_CLOCK_SERIAL	0
#define PERVASIVE_MSIF_CLOCK_PARALLEL_4 1
#define PERVASIVE_MSIF_CLOCK_PARALLEL_8 2
#define PERVASIVE_MSIF_CLOCK_FAST	BIT(2)

/* The pending bits pervasive_msif_clear_interrupt() returns */
#define PERVASIVE_MSIF_CARD_REMOVED  BIT(0)
#define PERVASIVE_MSIF_CARD_INSERTED BIT(1)

/*
 * Clock gate bits of the display pipeline of a DSI port. An access to the IFTU,
 * its plane B or the DSI port hangs the bus without the clock of the IFTU, of
 * plane B or of the timing generator.
 */
#define PERVASIVE_DSI_CLOCK_IFTU    BIT(0) /* The IFTU with both planes */
#define PERVASIVE_DSI_CLOCK_TIMING  BIT(1) /* The timing generator */
#define PERVASIVE_DSI_CLOCK_PACKET  BIT(2) /* The part that sends the packets */
#define PERVASIVE_DSI_CLOCK_PLANE_B BIT(3) /* Plane B of the IFTU, needs IFTU */
#define PERVASIVE_DSI_CLOCK_ALL                                  \
	(PERVASIVE_DSI_CLOCK_IFTU | PERVASIVE_DSI_CLOCK_TIMING | \
	 PERVASIVE_DSI_CLOCK_PACKET | PERVASIVE_DSI_CLOCK_PLANE_B)

/* And its reset bits, plane B has none of its own */
#define PERVASIVE_DSI_RESET_IFTU   BIT(0)
#define PERVASIVE_DSI_RESET_TIMING BIT(1)
#define PERVASIVE_DSI_RESET_PACKET BIT(2)
#define PERVASIVE_DSI_RESET_ALL                                  \
	(PERVASIVE_DSI_RESET_IFTU | PERVASIVE_DSI_RESET_TIMING | \
	 PERVASIVE_DSI_RESET_PACKET)

uint32_t pervasive_get_soc_revision(void);

void pervasive_uart_clock_enable(int port);
void pervasive_uart_reset_disable(int port);

void pervasive_gpio_clock_enable(void);
void pervasive_gpio_reset_disable(void);

void pervasive_i2c_clock_enable(int port);
void pervasive_i2c_reset_disable(int port);

void pervasive_spi_clock_enable(int port);
void pervasive_spi_clock_disable(int port);
void pervasive_spi_reset_disable(int port);

/* The I2S ports of enum i2s_port, a reset puts the registers back */
void pervasive_i2s_clock_enable(int port);
void pervasive_i2s_clock_disable(int port);
void pervasive_i2s_reset_enable(int port);
void pervasive_i2s_reset_disable(int port);

void pervasive_spdif_clock_enable(void);
void pervasive_spdif_clock_disable(void);
void pervasive_spdif_reset_enable(void);
void pervasive_spdif_reset_disable(void);

/* Clock gate and reset bits of a DSI port, PERVASIVE_DSI_* masks */
void pervasive_dsi_clock_enable(int port, uint32_t mask);
void pervasive_dsi_reset_disable(int port, uint32_t mask);
void pervasive_dsi_reset_enable(int port, uint32_t mask);
/* True when the port is clocked and out of reset, its registers answer */
bool pervasive_dsi_is_running(int port);

void pervasive_msif_clock_enable(void);
void pervasive_msif_clock_disable(void);
void pervasive_msif_reset_disable(void);
void pervasive_msif_reset_enable(void);

void pervasive_sdif_clock_enable(int port);
void pervasive_sdif_clock_disable(int port);
void pervasive_sdif_reset_disable(int port);
void pervasive_sdif_reset_enable(int port);
/* The port has its clock and is out of reset, so its registers answer */
bool pervasive_sdif_is_running(int port);

/* Clock gate and reset bits of a USB bus, PERVASIVE_USB_* masks */
void pervasive_usb_clock_enable(int port, uint32_t mask);
void pervasive_usb_clock_disable(int port, uint32_t mask);
void pervasive_usb_reset_enable(int port, uint32_t mask);
void pervasive_usb_reset_disable(int port, uint32_t mask);
/* Which controller drives the PHY of a bus, a PERVASIVE_USB_MODE_* value */
void pervasive_usb_set_mode(int port, uint32_t value);
/* The 2 bit port control field of a bus, PERVASIVE_USB_PORT_CONTROL_* */
void pervasive_usb_set_port_control(int port, uint32_t value);
/* Two PHY settings of a bus, the values come from usb_phy.c */
void pervasive_usb_set_phy_config(int port, uint32_t config0, uint32_t config1);
/* True once the USB PHY of a bus is up */
bool pervasive_usb_phy_ready(int port);
/* True while VBUS is on the bus */
bool pervasive_usb_vbus(int port);

void pervasive_dsi_set_pixel_clock(int port, int pixelclock);
void pervasive_dsi_control_clear(int port);
void pervasive_dsi_control_set(int port);

/* The clock pin of the audio codec, 24.576 MHz */
void pervasive_audio_codec_clock_set_enabled(bool enable);

/* HDMI CEC clock output */
void pervasive_cec_clock_out_set_enabled(bool enable);

/* True while a memory card is in the slot */
bool pervasive_msif_card_inserted(void);
/* Returns the pending memory card insert and remove bits, and clears them */
uint32_t pervasive_msif_clear_interrupt(void);
void pervasive_msif_set_clock(uint32_t clock);

void pervasive_sdif_set_config(int port, uint32_t value);
/* value 1 runs the port at 1.8 V, 0 at 3.3 V */
void pervasive_sdif_set_1v8(int port, uint32_t value);
void pervasive_sdif_set_mode(int port, uint32_t value);

#endif
