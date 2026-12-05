/*
 * Mbed TLS configuration for libbaremetal: only the ciphers the memory card
 * authentication needs, with no entropy, time or allocator support.
 */
#ifndef LIBBAREMETAL_MBEDTLS_CONFIG_H
#define LIBBAREMETAL_MBEDTLS_CONFIG_H

/* No allocator: mbedtls_calloc() fails, and AES and DES never call it */
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MEMORY
#define MBEDTLS_PLATFORM_NO_STD_FUNCTIONS

#define MBEDTLS_AES_C
#define MBEDTLS_DES_C
#define MBEDTLS_CIPHER_MODE_CBC

#endif
