/* SPDX-License-Identifier: MIT */
#ifndef INTERRUPTS_H
#define INTERRUPTS_H

/*
 * The interrupt lines of the ARM, numbers as in the interrupt controller. A device tree
 * counts from 32: line 224 is <GIC_SPI 192>.
 *
 * Write the priority of a line before it is enabled, any value will do, also the 0 it reads
 * after a reset. Without that a secure call never returns while the line is pending, even with
 * interrupts masked in the CPSR. Lines below 32 belong to each core, so each has to do it.
 *
 * All lines are levels unless it says edge here. An edge is a short pulse, the interrupt
 * controller has to be set to edge for it.
 *
 * Only the secure world can enable 33, 34, 96 to 111, 135 and 200 to 203. 68 to 74 belong
 * to the PSP hardware, 176 to 179 and 184 to development kits, 244 to a performance
 * monitor. All others that are not here are not known.
 */

/* Buses, see bus.h */
#define INTERRUPT_BUS_ERROR	   32
#define INTERRUPT_BUS_ERROR_SECURE 33 /* Secure */

/* Edge each time Venezia and Vip get their power, nothing when they lose it */
#define INTERRUPT_MEDIA_POWER 35

#define INTERRUPT_VFP_EXCEPTION(cpu) (36 + (cpu))
#define INTERRUPT_GPU		     52

/* One for each gate of a GPIO bus */
#define INTERRUPT_GPIO0(gate) (248 + (gate))
#define INTERRUPT_GPIO1(gate) ((gate) < 2 ? 253 + (gate) : 47 + (gate))

#define INTERRUPT_MSIF_CARD 60 /* The card detect pin */
#define INTERRUPT_MSIF	    61

/* The mailbox from Venezia, 16 words */
#define INTERRUPT_VENEZIA_MAILBOX(n) (80 + (n))

/* DMA controllers 0 to 3, 5 and 6 have one for each of their 2 channels */
#define INTERRUPT_DMAC(controller, channel) \
	(((controller) < 4 ? 112 : 114) + 2 * (controller) + (channel))
/* Controller 4 has one for 4 of its 16 channels */
#define INTERRUPT_DMAC4(channel) (120 + (channel) / 4)

#define INTERRUPT_WORD_TIMER(n)	      (128 + (n)) /* 7 is secure */
#define INTERRUPT_LONG_RANGE_TIMER(n) (136 + (n))

#define INTERRUPT_I2C(bus) (142 + (bus))

#define INTERRUPT_USB_OHCI(bus)	     (145 + 2 * (bus))
#define INTERRUPT_USB_EHCI(bus)	     (146 + 2 * (bus))
/* The device controller, buses 1 and 2. Four lines, its masks pick what comes on which */
#define INTERRUPT_USB_DEVICE(bus, n) (147 + 4 * (bus) + (n))
/* See PERVASIVE2_REG_USB_PHY_INTERRUPT */
#define INTERRUPT_USB_PHY(bus)	     ((bus) == 0 ? 190 : 158 + 6 * (bus))
/* Buses 1 and 2, see PERVASIVE2_REG_USB_VBUS_INTERRUPT */
#define INTERRUPT_USB_VBUS(bus)	     (159 + 6 * (bus))

/* Camera ports, see camera.h */
#define INTERRUPT_CSI(port)	  (160 + 2 * (port)) /* Packets and READY */
#define INTERRUPT_CSI_ERROR(port) (161 + 2 * (port))
#define INTERRUPT_CIF(port)	  (166 + 2 * (port))

/* The ports in this order, the clock ports 3 and 5 have none */
#define INTERRUPT_I2S7	192
#define INTERRUPT_I2S0	193
#define INTERRUPT_I2S1	194
#define INTERRUPT_I2S4	195
#define INTERRUPT_I2S2	196
#define INTERRUPT_SPDIF 246

/* The planes A (0) and B (1) of the display controllers */
#define INTERRUPT_IFTU(bus, plane) (204 + 2 * (bus) + (plane))
#define INTERRUPT_IFTU2		   255

/* The packets, answers and errors of a DSI port, and its lines and fields */
#define INTERRUPT_DSI_PACKET(bus) ((bus) == 0 ? 211 : 208)
#define INTERRUPT_DSI_LINE(bus)	  ((bus) == 0 ? 213 : 210)
/* Edge at each field start. DSI_REG_FIELD_PULSE_LENGTH is the length of it */
#define INTERRUPT_DSI_FIELD(bus)  ((bus) == 0 ? 212 : 209)

#define INTERRUPT_SUB_LCD 216

#define INTERRUPT_SDIF(host) (220 + (host))
#define INTERRUPT_UART(bus)  (224 + (bus))
#define INTERRUPT_SPI(bus)   (232 + (bus))

#endif
