/* SPDX-License-Identifier: MIT */
#ifndef L2C_H
#define L2C_H

#include "utils.h"

/*
 * The second level cache of the ARM cores, an ARM L2C-310 (PL310) r3p1: 2 MiB, 16 ways,
 * lines of 32 bytes. All registers are in the ARM L2C-310 Technical Reference Manual.
 *
 * The secure kernel boot loader (SKBL) sets it up and turns it on at each start, before
 * the non-secure world starts. A payload runs there, so it finds the cache on, with the
 * values below. It can read them, but a write to CONTROL, AUX, the latencies, PREFETCH or
 * POWER is a data abort. SMC_L2_CONTROL and SMC_L2_AUX write the first two. The registers
 * to clean and invalidate can be written.
 *
 * With the MMU off nothing goes through this cache. A payload that turns on the data
 * caches has to know:
 *
 * - Some old lines with changed data are still in the cache at the start. Write them out
 *   before memory is used: L2C_WAY_ALL to CLEAN_INVALIDATE_WAY, wait until it reads 0,
 *   then write 0 to SYNC. Memory that was written past the cache before that has to be
 *   invalidated by address first, also the payload itself.
 * - Never turn the cache off, and never clear L2C_AUX_FULL_LINE_ZERO, while a first level
 *   data cache is on. The cores send a line of zeros without its data (ACTLR bit 3, which
 *   a payload cannot clear), and without this bit 24 of its 32 bytes keep the old value.
 * - Normal memory that is shareable and not cacheable, what Linux uses for DMA, still
 *   finds old lines in this cache unless L2C_AUX_SHARED_OVERRIDE is set. Strongly
 *   ordered, device and not shareable memory goes past it.
 */
#define L2C ((void *)0x1A002000)

#define L2C_REG_CACHE_ID	0x000 /* 0x410000C7 */
#define L2C_REG_CACHE_TYPE	0x004 /* 0x1E440440 */
#define L2C_REG_CONTROL		0x100 /* 1 */
#define L2C_REG_AUX		0x104 /* 0x60090001, change it only while off */
#define L2C_REG_TAG_LATENCY	0x108 /* 0 */
#define L2C_REG_DATA_LATENCY	0x10C /* 0x131 */
#define L2C_REG_EVENT_CONTROL	0x200
#define L2C_REG_EVENT_CONFIG(n) (0x208 - 4 * (n)) /* 0 and 1 */
#define L2C_REG_EVENT_COUNT(n)	(0x210 - 4 * (n))
#define L2C_REG_INTERRUPT_MASK	0x214
#define L2C_REG_INTERRUPT_STATUS_MASKED 0x218
#define L2C_REG_INTERRUPT_STATUS	0x21C
#define L2C_REG_INTERRUPT_CLEAR		0x220
#define L2C_REG_SYNC			0x730
#define L2C_REG_INVALIDATE_LINE		0x770 /* Physical address */
#define L2C_REG_INVALIDATE_WAY		0x77C
#define L2C_REG_CLEAN_LINE		0x7B0
#define L2C_REG_CLEAN_LINE_INDEX	0x7B8
#define L2C_REG_CLEAN_WAY		0x7BC
#define L2C_REG_CLEAN_INVALIDATE_LINE	0x7F0
#define L2C_REG_CLEAN_INVALIDATE_INDEX	0x7F8
#define L2C_REG_CLEAN_INVALIDATE_WAY 0x7FC /* Takes about 1 ms for all ways */
#define L2C_REG_LOCKDOWN_DATA(n)     (0x900 + 8 * (n)) /* 0 to 7 */
#define L2C_REG_LOCKDOWN_INSTRUCTION(n) (0x904 + 8 * (n))
#define L2C_REG_FILTER_START		0xC00
#define L2C_REG_FILTER_END		0xC04
#define L2C_REG_DEBUG			0xF40
#define L2C_REG_PREFETCH		0xF60 /* 0x21000000 */
#define L2C_REG_POWER			0xF80 /* 2 */

#define L2C_LINE_SIZE 32
#define L2C_WAY_ALL   GENMASK(15, 0)

#define L2C_CONTROL_ENABLE BIT(0)

#define L2C_AUX_FULL_LINE_ZERO	BIT(0)
#define L2C_AUX_16_WAYS		BIT(16)
#define L2C_AUX_WAY_SIZE_MASK	GENMASK(19, 17) /* 8 KiB << n, 4 is 128 KiB */
#define L2C_AUX_EVENT_BUS	BIT(20)
#define L2C_AUX_PARITY		BIT(21)
#define L2C_AUX_SHARED_OVERRIDE BIT(22)
#define L2C_AUX_NS_LOCKDOWN	BIT(26)
#define L2C_AUX_NS_INTERRUPT	BIT(27)
/* Off at the start. With it the CPU reads the DRAM in order about 55% faster */
#define L2C_AUX_DATA_PREFETCH	BIT(28)
#define L2C_AUX_INSTRUCTION_PREFETCH BIT(29)
#define L2C_AUX_EARLY_RESPONSE	     BIT(30)

/* Both latency registers, cycles - 1 */
#define L2C_LATENCY_SETUP_MASK GENMASK(2, 0)
#define L2C_LATENCY_READ_MASK  GENMASK(6, 4)
#define L2C_LATENCY_WRITE_MASK GENMASK(10, 8)

#define L2C_PREFETCH_OFFSET_MASK      GENMASK(4, 0)
#define L2C_PREFETCH_DROP	      BIT(24)
#define L2C_PREFETCH_INSTRUCTION      BIT(29)
#define L2C_PREFETCH_DATA	      BIT(28)
#define L2C_PREFETCH_DOUBLE_LINE_FILL BIT(30)

#define L2C_POWER_STANDBY	BIT(0)
#define L2C_POWER_DYNAMIC_CLOCK BIT(1)

#endif
