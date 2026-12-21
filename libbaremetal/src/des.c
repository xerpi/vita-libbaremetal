/* SPDX-License-Identifier: MIT */
#include "des.h"
#include "libc.h"

#define DES_ROUNDS   16
/* The CMAC constant of NIST SP 800-38B for 64 bit blocks */
#define DES_CMAC_RB  0x1B
/* The first padding bit of an incomplete last CMAC block */
#define DES_CMAC_PAD 0x80

/*
 * The tables of FIPS 46-3. Permutation entries number the input bits from
 * 1, the most significant one.
 */

/* clang-format off */
static const uint8_t des_ip[64] = {
	58, 50, 42, 34, 26, 18, 10, 2,
	60, 52, 44, 36, 28, 20, 12, 4,
	62, 54, 46, 38, 30, 22, 14, 6,
	64, 56, 48, 40, 32, 24, 16, 8,
	57, 49, 41, 33, 25, 17,  9, 1,
	59, 51, 43, 35, 27, 19, 11, 3,
	61, 53, 45, 37, 29, 21, 13, 5,
	63, 55, 47, 39, 31, 23, 15, 7,
};

static const uint8_t des_fp[64] = {
	40, 8, 48, 16, 56, 24, 64, 32,
	39, 7, 47, 15, 55, 23, 63, 31,
	38, 6, 46, 14, 54, 22, 62, 30,
	37, 5, 45, 13, 53, 21, 61, 29,
	36, 4, 44, 12, 52, 20, 60, 28,
	35, 3, 43, 11, 51, 19, 59, 27,
	34, 2, 42, 10, 50, 18, 58, 26,
	33, 1, 41,  9, 49, 17, 57, 25,
};

static const uint8_t des_e[48] = {
	32,  1,  2,  3,  4,  5,
	 4,  5,  6,  7,  8,  9,
	 8,  9, 10, 11, 12, 13,
	12, 13, 14, 15, 16, 17,
	16, 17, 18, 19, 20, 21,
	20, 21, 22, 23, 24, 25,
	24, 25, 26, 27, 28, 29,
	28, 29, 30, 31, 32,  1,
};

static const uint8_t des_p[32] = {
	16,  7, 20, 21, 29, 12, 28, 17,
	 1, 15, 23, 26,  5, 18, 31, 10,
	 2,  8, 24, 14, 32, 27,  3,  9,
	19, 13, 30,  6, 22, 11,  4, 25,
};

static const uint8_t des_pc1[56] = {
	57, 49, 41, 33, 25, 17,  9,
	 1, 58, 50, 42, 34, 26, 18,
	10,  2, 59, 51, 43, 35, 27,
	19, 11,  3, 60, 52, 44, 36,
	63, 55, 47, 39, 31, 23, 15,
	 7, 62, 54, 46, 38, 30, 22,
	14,  6, 61, 53, 45, 37, 29,
	21, 13,  5, 28, 20, 12,  4,
};

static const uint8_t des_pc2[48] = {
	14, 17, 11, 24,  1,  5,
	 3, 28, 15,  6, 21, 10,
	23, 19, 12,  4, 26,  8,
	16,  7, 27, 20, 13,  2,
	41, 52, 31, 37, 47, 55,
	30, 40, 51, 45, 33, 48,
	44, 49, 39, 56, 34, 53,
	46, 42, 50, 36, 29, 32,
};

/* Left rotations of the key halves before each round */
static const uint8_t des_shifts[DES_ROUNDS] = {
	1, 1, 2, 2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 2, 1,
};

/* S1 to S8, row by row */
static const uint8_t des_sbox[8][64] = {
	{
		14,  4, 13,  1,  2, 15, 11,  8,  3, 10,  6, 12,  5,  9,  0,  7,
		 0, 15,  7,  4, 14,  2, 13,  1, 10,  6, 12, 11,  9,  5,  3,  8,
		 4,  1, 14,  8, 13,  6,  2, 11, 15, 12,  9,  7,  3, 10,  5,  0,
		15, 12,  8,  2,  4,  9,  1,  7,  5, 11,  3, 14, 10,  0,  6, 13,
	},
	{
		15,  1,  8, 14,  6, 11,  3,  4,  9,  7,  2, 13, 12,  0,  5, 10,
		 3, 13,  4,  7, 15,  2,  8, 14, 12,  0,  1, 10,  6,  9, 11,  5,
		 0, 14,  7, 11, 10,  4, 13,  1,  5,  8, 12,  6,  9,  3,  2, 15,
		13,  8, 10,  1,  3, 15,  4,  2, 11,  6,  7, 12,  0,  5, 14,  9,
	},
	{
		10,  0,  9, 14,  6,  3, 15,  5,  1, 13, 12,  7, 11,  4,  2,  8,
		13,  7,  0,  9,  3,  4,  6, 10,  2,  8,  5, 14, 12, 11, 15,  1,
		13,  6,  4,  9,  8, 15,  3,  0, 11,  1,  2, 12,  5, 10, 14,  7,
		 1, 10, 13,  0,  6,  9,  8,  7,  4, 15, 14,  3, 11,  5,  2, 12,
	},
	{
		 7, 13, 14,  3,  0,  6,  9, 10,  1,  2,  8,  5, 11, 12,  4, 15,
		13,  8, 11,  5,  6, 15,  0,  3,  4,  7,  2, 12,  1, 10, 14,  9,
		10,  6,  9,  0, 12, 11,  7, 13, 15,  1,  3, 14,  5,  2,  8,  4,
		 3, 15,  0,  6, 10,  1, 13,  8,  9,  4,  5, 11, 12,  7,  2, 14,
	},
	{
		 2, 12,  4,  1,  7, 10, 11,  6,  8,  5,  3, 15, 13,  0, 14,  9,
		14, 11,  2, 12,  4,  7, 13,  1,  5,  0, 15, 10,  3,  9,  8,  6,
		 4,  2,  1, 11, 10, 13,  7,  8, 15,  9, 12,  5,  6,  3,  0, 14,
		11,  8, 12,  7,  1, 14,  2, 13,  6, 15,  0,  9, 10,  4,  5,  3,
	},
	{
		12,  1, 10, 15,  9,  2,  6,  8,  0, 13,  3,  4, 14,  7,  5, 11,
		10, 15,  4,  2,  7, 12,  9,  5,  6,  1, 13, 14,  0, 11,  3,  8,
		 9, 14, 15,  5,  2,  8, 12,  3,  7,  0,  4, 10,  1, 13, 11,  6,
		 4,  3,  2, 12,  9,  5, 15, 10, 11, 14,  1,  7,  6,  0,  8, 13,
	},
	{
		 4, 11,  2, 14, 15,  0,  8, 13,  3, 12,  9,  7,  5, 10,  6,  1,
		13,  0, 11,  7,  4,  9,  1, 10, 14,  3,  5, 12,  2, 15,  8,  6,
		 1,  4, 11, 13, 12,  3,  7, 14, 10, 15,  6,  8,  0,  5,  9,  2,
		 6, 11, 13,  8,  1,  4, 10,  7,  9,  5,  0, 15, 14,  2,  3, 12,
	},
	{
		13,  2,  8,  4,  6, 15, 11,  1, 10,  9,  3, 14,  5,  0, 12,  7,
		 1, 15, 13,  8, 10,  3,  7,  4, 12,  5,  6, 11,  0, 14,  9,  2,
		 7, 11,  4,  1,  9, 12, 14,  2,  0,  6, 10, 13, 15,  3,  5,  8,
		 2,  1, 14,  7,  4, 10,  8, 13, 15, 12,  9,  0,  3,  5,  6, 11,
	},
};
/* clang-format on */

static uint64_t des_permute(uint64_t in, int in_bits, const uint8_t *table,
			    int out_bits)
{
	uint64_t out = 0;
	int i;

	for (i = 0; i < out_bits; i++)
		out = (out << 1) | ((in >> (in_bits - table[i])) & 1);

	return out;
}

static uint64_t des_load(const uint8_t *p)
{
	uint64_t v = 0;
	int i;

	for (i = 0; i < DES_BLOCK_SIZE; i++)
		v = (v << 8) | p[i];

	return v;
}

static void des_store(uint8_t *p, uint64_t v)
{
	int i;

	for (i = DES_BLOCK_SIZE - 1; i >= 0; i--) {
		p[i] = v;
		v >>= 8;
	}
}

static uint32_t des_rotl28(uint32_t v, int n)
{
	return ((v << n) | (v >> (28 - n))) & 0xFFFFFFF;
}

/* The 48 bit round keys of one 64 bit key */
static void des_key_schedule(const uint8_t key[DES_BLOCK_SIZE],
			     uint64_t subkeys[DES_ROUNDS])
{
	const uint64_t cd = des_permute(des_load(key), 64, des_pc1, 56);
	uint32_t c = cd >> 28;
	uint32_t d = cd & 0xFFFFFFF;
	int i;

	for (i = 0; i < DES_ROUNDS; i++) {
		c = des_rotl28(c, des_shifts[i]);
		d = des_rotl28(d, des_shifts[i]);
		subkeys[i] =
			des_permute(((uint64_t)c << 28) | d, 56, des_pc2, 48);
	}
}

/* The cipher function f */
static uint32_t des_f(uint32_t r, uint64_t subkey)
{
	const uint64_t e = des_permute(r, 32, des_e, 48) ^ subkey;
	uint32_t s = 0;
	uint32_t six;
	int i;

	for (i = 0; i < 8; i++) {
		six = (e >> (42 - 6 * i)) & 0x3F;
		s = (s << 4) | des_sbox[i][((six & 0x20) | ((six & 1) << 4)) |
					   ((six >> 1) & 0xF)];
	}

	return des_permute(s, 32, des_p, 32);
}

/* One DES pass, decrypting when the round keys are walked backwards */
static uint64_t des_crypt_block(const uint64_t subkeys[DES_ROUNDS],
				uint64_t block, bool decrypt)
{
	const uint64_t x = des_permute(block, 64, des_ip, 64);
	uint32_t l = x >> 32;
	uint32_t r = x;
	uint32_t t;
	int i;

	for (i = 0; i < DES_ROUNDS; i++) {
		t = r;
		r = l ^ des_f(r, subkeys[decrypt ? DES_ROUNDS - 1 - i : i]);
		l = t;
	}

	return des_permute(((uint64_t)r << 32) | l, 64, des_fp, 64);
}

/* The subkeys of the three keys of a triple DES key */
struct des3_schedule {
	uint64_t k1[DES_ROUNDS];
	uint64_t k2[DES_ROUNDS];
	uint64_t k3[DES_ROUNDS];
};

static void des3_key_schedule(const uint8_t key[DES3_KEY_SIZE],
			      struct des3_schedule *schedule)
{
	des_key_schedule(&key[0], schedule->k1);
	des_key_schedule(&key[8], schedule->k2);
	des_key_schedule(&key[16], schedule->k3);
}

static uint64_t des3_encrypt_block(const struct des3_schedule *schedule,
				   uint64_t block)
{
	block = des_crypt_block(schedule->k1, block, false);
	block = des_crypt_block(schedule->k2, block, true);
	return des_crypt_block(schedule->k3, block, false);
}

void des3_cbc_encrypt(void *dst, const void *src, size_t size,
		      const uint8_t key[DES3_KEY_SIZE],
		      uint8_t iv[DES_BLOCK_SIZE])
{
	struct des3_schedule schedule;
	const uint8_t *in = src;
	uint8_t *out = dst;
	uint64_t chain = des_load(iv);
	size_t i;

	des3_key_schedule(key, &schedule);

	for (i = 0; i + DES_BLOCK_SIZE <= size; i += DES_BLOCK_SIZE) {
		chain = des3_encrypt_block(&schedule, chain ^ des_load(&in[i]));
		des_store(&out[i], chain);
	}

	des_store(iv, chain);
}

/* A CMAC subkey: the block shifted left by one, Rb folded in on a carry */
static uint64_t des_cmac_subkey(uint64_t block)
{
	return (block << 1) ^ (block >> 63 ? DES_CMAC_RB : 0);
}

void des3_cmac(uint8_t mac[DES_BLOCK_SIZE], const void *data, size_t size,
	       const uint8_t key[DES3_KEY_SIZE])
{
	struct des3_schedule schedule;
	const uint8_t *in = data;
	uint8_t pad[DES_BLOCK_SIZE] = {};
	uint64_t k1, k2, last, chain = 0;
	/* Every block but the last one, which may be empty or incomplete */
	const size_t blocks = size ? (size - 1) / DES_BLOCK_SIZE : 0;
	const size_t rest = size - blocks * DES_BLOCK_SIZE;
	size_t i;

	des3_key_schedule(key, &schedule);
	k1 = des_cmac_subkey(des3_encrypt_block(&schedule, 0));
	k2 = des_cmac_subkey(k1);

	for (i = 0; i < blocks; i++) {
		chain = des3_encrypt_block(
			&schedule, chain ^ des_load(&in[i * DES_BLOCK_SIZE]));
	}

	if (rest == DES_BLOCK_SIZE) {
		last = des_load(&in[blocks * DES_BLOCK_SIZE]) ^ k1;
	} else {
		memcpy(pad, &in[blocks * DES_BLOCK_SIZE], rest);
		pad[rest] = DES_CMAC_PAD;
		last = des_load(pad) ^ k2;
	}

	des_store(mac, des3_encrypt_block(&schedule, chain ^ last));
}
