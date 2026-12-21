/* SPDX-License-Identifier: MIT */
#ifndef UTILS_H
#define UTILS_H

#include <stddef.h>
#include <stdint.h>

/* The struct of type that holds ptr in its member */
#define container_of(ptr, type, member) \
	((type *)((char *)(ptr) - offsetof(type, member)))

#define BIT(x)	      (1U << (x))
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#define ALIGN(x, a)   (((x) + (a) - 1) & ~((a) - 1))

#define dmb() __asm__ volatile("dmb\n\t" ::: "memory")
#define dsb() __asm__ volatile("dsb\n\t" ::: "memory")
#define wfe() __asm__ volatile("wfe\n\t" ::: "memory")

/*
 * Check cond up to tries times, true as soon as it holds and false if it
 * never did. POLL_TRIES is enough for any device that is going to answer.
 */
#define POLL_TRIES 1000000
#define POLL_UNTIL(cond, tries)                               \
	({                                                    \
		uint32_t poll_tries_ = (tries);               \
		bool poll_ok_;                                \
		while (!(poll_ok_ = (cond)) && --poll_tries_) \
			;                                     \
		poll_ok_;                                     \
	})

/* Secure monitor calls */
#define SMC_CDRAM_ENABLE		0x117
#define SMC_RESET_DEVICE		0x11A
/* Raises an interrupt in the secure world, the argument picks which */
#define SMC_SECURE_INTERRUPT		0x13C
/* The secure interrupt that finishes the eMMC reset */
#define SMC_SECURE_INTERRUPT_EMMC_RESET 3

static inline uint32_t rbit(uint32_t x)
{
	uint32_t xrev;
	__asm__ volatile("rbit %0, %1\n\t" : "=r"(xrev) : "r"(x));
	return xrev;
}

static inline uint8_t bitrev8(uint8_t x)
{
	return rbit(x) >> 24;
}

static inline uint16_t bswap16(uint16_t x)
{
	return __builtin_bswap16(x);
}

static inline uint8_t read8(const volatile void *addr)
{
	return *(const volatile uint8_t *)addr;
}

static inline uint16_t read16(const volatile void *addr)
{
	return *(const volatile uint16_t *)addr;
}

static inline uint32_t read32(const volatile void *addr)
{
	return *(const volatile uint32_t *)addr;
}

static inline void write8(uint8_t val, volatile void *addr)
{
	*(volatile uint8_t *)addr = val;
}

static inline void write16(uint16_t val, volatile void *addr)
{
	*(volatile uint16_t *)addr = val;
}

static inline void write32(uint32_t val, volatile void *addr)
{
	*(volatile uint32_t *)addr = val;
}

/* Read a register, clear the bits in clear, set the bits in set, write it back */
static inline void clrsetbits32(volatile void *addr, uint32_t clear,
				uint32_t set)
{
	write32((read32(addr) & ~clear) | set, addr);
}

static inline void setbits32(volatile void *addr, uint32_t set)
{
	write32(read32(addr) | set, addr);
}

static inline void clrbits32(volatile void *addr, uint32_t clear)
{
	write32(read32(addr) & ~clear, addr);
}

/* Byte by byte loads, for fields at any alignment */
static inline uint16_t le_u16_load(const void *addr)
{
	const uint8_t *p = addr;

	return p[0] | (p[1] << 8);
}

static inline uint16_t be_u16_load(const void *addr)
{
	const uint8_t *p = addr;

	return (p[0] << 8) | p[1];
}

static inline uint32_t le_u32_load(const void *addr)
{
	const uint8_t *p = addr;

	return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Big endian 64 bit values in a single access, addr must be 8 byte aligned */
static inline uint64_t be_u64_load(const void *addr)
{
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
	return __builtin_bswap64(*(uint64_t *)addr);
#else
	return *(uint64_t *)addr;
#endif
}

static inline void be_u64_store(void *addr, uint64_t val)
{
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
	*(uint64_t *)addr = __builtin_bswap64(val);
#else
	*(uint64_t *)addr = val;
#endif
}

static inline uint32_t smc(uint32_t cmd, uint32_t arg1, uint32_t arg2,
			   uint32_t arg3, uint32_t arg4)
{
	register uint32_t r0 __asm__("r0") = arg1;
	register uint32_t r1 __asm__("r1") = arg2;
	register uint32_t r2 __asm__("r2") = arg3;
	register uint32_t r3 __asm__("r3") = arg4;
	register const uint32_t r12 __asm__("r12") = cmd;

	__asm__ volatile("smc #0\n\t"
			 : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3)
			 : "r"(r12));

	return r0;
}

uint32_t get_cpu_id(void);

#endif
