/*
 * Copyright 2025 NIBE AB
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
/**
 * @file
 * @brief mbedTLS implementation of the TLS RNG interface: CTR_DRBG with mbedTLS 3.6, the PSA random generator with
 *        mbedTLS 4
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_RNG_MBEDTLS_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_RNG_MBEDTLS_H_

#include <stddef.h>

#include "src/common/eebus_malloc.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_rng_interface.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Entropy source of the platform. The signature is that of mbedtls_entropy_f_source_ptr of mbedTLS 3.6, which
 *        mbedTLS 4 does not have any more.
 */
typedef int (*TlsRngEntropySource)(void* data, unsigned char* output, size_t len, size_t* olen);

/**
 * @brief Creates the generator of the TLS code. Its Random method is thread-safe. With mbedTLS 4 that needs
 *        MBEDTLS_THREADING_C, see native_websocket.md.
 *
 * With mbedTLS 3.6 it is a CTR_DRBG generator, seeded from the entropy sources of mbedTLS and @p entropy_source.
 * With mbedTLS 4 it draws from the PSA random generator, and initializes PSA, which is idempotent.
 * @param entropy_source Entropy source of the platform. With mbedTLS 3.6 it is added to the entropy sources that
 *        mbedTLS has built in. Pass NULL on a platform where mbedTLS has its own entropy source. Without any source
 *        seeding fails. With mbedTLS 4 the parameter is not used: the firmware gives mbedTLS its entropy by defining
 *        mbedtls_platform_get_entropy() (MBEDTLS_PSA_DRIVER_GET_ENTROPY) or mbedtls_psa_external_get_random()
 *        (MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG). Pass NULL.
 * @return The generator, or NULL if allocation, seeding or the PSA initialization failed. Release it with
 *         TlsRngMbedtlsDelete().
 */
TlsRngObject* TlsRngMbedtlsCreate(TlsRngEntropySource entropy_source);

/**
 * @brief Destructs and frees a generator created by TlsRngMbedtlsCreate()
 * @param rng Generator to delete, may be NULL
 */
static inline void TlsRngMbedtlsDelete(TlsRngObject* rng) {
  if (rng != NULL) {
    TLS_RNG_DESTRUCT(rng);
    EEBUS_FREE(rng);
  }
}

/**
 * @brief Sets the shared random number generator that the mbedTLS connections and the Websocket code draw from.
 *
 * Must be called once from single-threaded startup, before any Websocket instance is created.
 * Without calling TlsMbedtlsRngInit(), the TLS configure step and the random method of the TLS connections fail.
 * It is not thread-safe, and it fails if a generator is already set, until TlsMbedtlsRngDeinit().
 * @param rng Generator to use, allocated with EEBUS_MALLOC and with a thread-safe Random method. Use
 *        TlsRngMbedtlsCreate() to give the platform's entropy source to mbedTLS. On success the generator belongs to
 *        this module and TlsMbedtlsRngDeinit() deletes it. On failure the caller still owns @p rng.
 * @return 0 on success, -1 if @p rng is NULL or a generator is already set
 */
int TlsMbedtlsRngInit(TlsRngObject* rng);

/**
 * @brief Deletes the shared random number generator that TlsMbedtlsRngInit() set.
 *
 * Call it from single-threaded shutdown, after the last Websocket instance is deleted, as they use the generator.
 * Afterwards TlsMbedtlsRngInit() can set a generator again. It does nothing if no generator is set.
 */
void TlsMbedtlsRngDeinit(void);

/**
 * @brief Gives the shared random number generator that TlsMbedtlsRngInit() set
 * @return The generator, or NULL if TlsMbedtlsRngInit() did not succeed before. It stays valid until
 * TlsMbedtlsRngDeinit().
 */
TlsRngObject* TlsMbedtlsRngGet(void);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_RNG_MBEDTLS_H_
