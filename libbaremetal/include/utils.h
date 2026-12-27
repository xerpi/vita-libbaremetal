/* SPDX-License-Identifier: MIT */
#ifndef UTILS_H
#define UTILS_H

#include <stddef.h>
#include <stdint.h>

/* The struct of type that holds ptr in its member */
#define container_of(ptr, type, member) \
	((type *)((char *)(ptr) - offsetof(type, member)))

#define BIT(x)		   (1U << (x))
/* Bits high to low, both included. As in Linux, the high one comes first */
#define GENMASK(high, low) ((~0U << (low)) & (~0U >> (31 - (high))))
/* A value at the place of the field in mask, and the value of a field */
#define FIELD_PREP(mask, val) \
	(((uint32_t)(val) << __builtin_ctz(mask)) & (mask))
#define FIELD_GET(mask, reg) (((reg) & (mask)) >> __builtin_ctz(mask))
#define ARRAY_SIZE(x)	     (sizeof(x) / sizeof((x)[0]))
#define ALIGN(x, a)	     (((x) + (a) - 1) & ~((a) - 1))

/*
 * The smaller and the larger of two values, each argument is evaluated once.
 * Signed and unsigned do not mix, a negative value would turn into a large one.
 * Constants of 0 and up go with both.
 */
#define min(a, b)                                   \
	({                                          \
		auto min_a_ = (a);                  \
		auto min_b_ = (b);                  \
		CHECK_SIGNS_(min_a_, min_b_, a, b); \
		min_a_ < min_b_ ? min_a_ : min_b_;  \
	})
#define max(a, b)                                   \
	({                                          \
		auto max_a_ = (a);                  \
		auto max_b_ = (b);                  \
		CHECK_SIGNS_(max_a_, max_b_, a, b); \
		max_a_ > max_b_ ? max_a_ : max_b_;  \
	})

/* For min() and max(): the types as they are, or promoted to int */
#define IS_SIGNED_(x) ((typeof(x))-1 < (typeof(x))1)
#define IS_NATURAL_(x) \
	__builtin_choose_expr(__builtin_constant_p(x), (x) >= 0, false)
#define CHECK_SIGNS_(x, y, a, b)                                            \
	static_assert(IS_SIGNED_(x) == IS_SIGNED_(y) ||                     \
			      IS_SIGNED_((x) + 0) == IS_SIGNED_((y) + 0) || \
			      IS_NATURAL_(a) || IS_NATURAL_(b),             \
		      "signed and unsigned")

#define dmb() __asm__ volatile("dmb\n\t" ::: "memory")
#define dsb() __asm__ volatile("dsb\n\t" ::: "memory")
#define wfe() __asm__ volatile("wfe\n\t" ::: "memory")
/* BPIALL, forget all jumps the branch predictor of this core has seen */
#define branch_predictor_invalidate()                                  \
	__asm__ volatile(                                              \
		"mcr p15, 0, %0, c7, c5, 6\n\tdsb\n\tisb\n\t" ::"r"(0) \
		: "memory")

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

/* Byte by byte loads and stores, for fields at any alignment */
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

static inline void le_u32_store(void *addr, uint32_t val)
{
	uint8_t *p = addr;

	p[0] = val;
	p[1] = val >> 8;
	p[2] = val >> 16;
	p[3] = val >> 24;
}

static inline uint32_t be_u32_load(const void *addr)
{
	const uint8_t *p = addr;

	return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

static inline void be_u32_store(void *addr, uint32_t val)
{
	uint8_t *p = addr;

	p[0] = val >> 24;
	p[1] = val >> 16;
	p[2] = val >> 8;
	p[3] = val;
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

uint32_t get_cpu_id(void);

#endif
