/* SPDX-License-Identifier: MIT */
#ifndef DES_H
#define DES_H

#include <stddef.h>
#include <stdint.h>

#define DES_BLOCK_SIZE 8
#define DES3_KEY_SIZE  24

/*
 * Triple DES (NIST SP 800-67, encrypt decrypt encrypt with three keys)
 * encryption in CBC mode. size is a multiple of DES_BLOCK_SIZE, dst may be
 * src, and iv ends up as the last ciphertext block.
 */
void des3_cbc_encrypt(void *dst, const void *src, size_t size,
		      const uint8_t key[DES3_KEY_SIZE],
		      uint8_t iv[DES_BLOCK_SIZE]);

#endif
