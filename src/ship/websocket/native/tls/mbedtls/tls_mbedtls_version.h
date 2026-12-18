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
 * @brief What the mbedTLS TLS backend does differently with mbedTLS 3.6 and mbedTLS 4
 *
 * tls_mbedtls_v3.c and tls_mbedtls_v4.c each implement the functions for one version, which they check by
 * MBEDTLS_VERSION_MAJOR, and tls_rng_mbedtls_v3.c and tls_rng_mbedtls_v4.c the generator of the random numbers. Both of
 * a pair are in the build and the one that does not match is empty. See native_websocket.md.
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_MBEDTLS_VERSION_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_MBEDTLS_VERSION_H_

#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <stddef.h>
#include <stdint.h>

#include "src/common/eebus_errors.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_rng_interface.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_rng_mbedtls.h"

#ifdef __cplusplus
extern "C" {
#endif

/** ECC operations per step of a restartable computation (TLS client only), see TlsMbedtlsHandshake() */
#ifndef TLS_MBEDTLS_ECP_MAX_OPS
#define TLS_MBEDTLS_ECP_MAX_OPS 100
#endif

/**
 * @brief Gives the size of the generator object, for TlsRngMbedtlsCreate() to allocate. It differs by the version.
 * @return Size in bytes
 */
size_t TlsMbedtlsGetRngSize(void);

/**
 * @brief Constructs the generator of the TLS code in memory of TlsMbedtlsGetRngSize() bytes, for
 *        TlsRngMbedtlsCreate(), which tells what it is with each version.
 *
 * The "virtual functions table" is set first, so TlsRngMbedtlsDelete() can release the object after a failure.
 * @param[out] rng Memory of the generator, which the caller allocated
 * @param entropy_source Entropy source of the platform, see TlsRngMbedtlsCreate()
 * @return kEebusErrorOk on success, an error otherwise
 */
EebusError TlsMbedtlsConstructRng(TlsRngObject* rng, TlsRngEntropySource entropy_source);

/**
 * @brief Computes the SHA-1 digest of the input, for TlsSha1()
 * @param input Data to hash
 * @param input_len Size of @p input
 * @param[out] output Receives the digest
 * @return 0 on success, a non-zero value otherwise
 */
int TlsMbedtlsSha1(const uint8_t* input, size_t input_len, uint8_t output[20]);

/**
 * @brief Parses the private key of the device, in PEM or DER format
 * @param[out] pk Empty context that receives the key
 * @param key Key
 * @param key_size Size of @p key, with the NUL for PEM
 * @param rng Generator of the TLS code. mbedTLS 3.6 gives it to the parser, mbedTLS 4 does not use it.
 * @return 0 on success, an mbedTLS error code otherwise
 */
int TlsMbedtlsParsePrivateKey(mbedtls_pk_context* pk, const uint8_t* key, size_t key_size, TlsRngObject* rng);

/**
 * @brief Sets up what the configuration of a TLS connection needs for the random numbers and the computation of ECC.
 *
 * mbedTLS 3.6 gets the generator as the RNG callback of the configuration. mbedTLS 4 draws from PSA by itself and
 * needs none. With MBEDTLS_ECP_RESTARTABLE the ECC computation runs in steps of TLS_MBEDTLS_ECP_MAX_OPS operations.
 * That limit is one for the whole process.
 * @param conf Configuration that mbedtls_ssl_config_defaults() has set up
 * @param rng Generator of the TLS code, which has to stay valid as long as the configuration
 */
void TlsMbedtlsConfigureCrypto(mbedtls_ssl_config* conf, TlsRngObject* rng);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_MBEDTLS_VERSION_H_
