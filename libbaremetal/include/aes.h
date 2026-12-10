/* SPDX-License-Identifier: MIT */
#ifndef AES_H
#define AES_H

#include <stddef.h>
#include <stdint.h>

#define AES_BLOCK_SIZE	16
#define AES128_KEY_SIZE 16

/*
 * AES-128 (FIPS-197) encryption in CBC mode. size is a multiple of
 * AES_BLOCK_SIZE, dst may be src, and iv ends up as the last ciphertext
 * block so the next call continues the chain.
 */
void aes128_cbc_encrypt(void *dst, const void *src, size_t size,
			const uint8_t key[AES128_KEY_SIZE],
			uint8_t iv[AES_BLOCK_SIZE]);

#endif
