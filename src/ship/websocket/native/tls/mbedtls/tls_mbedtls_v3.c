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
 * @brief The parts of the mbedTLS TLS backend for mbedTLS 3.6, see tls_mbedtls_version.h. Empty with mbedTLS 4.
 */

#include <mbedtls/version.h>

#if MBEDTLS_VERSION_MAJOR < 4

#include <mbedtls/ecp.h>
#include <mbedtls/sha1.h>

#include "src/ship/websocket/native/tls/mbedtls/tls_mbedtls_version.h"

int TlsMbedtlsSha1(const uint8_t* input, size_t input_len, uint8_t output[20]) {
  return mbedtls_sha1(input, input_len, output);
}

// Adapts the TLS RNG object to the random number callback of mbedTLS
static int RngCallback(void* p_rng, unsigned char* output, size_t output_len) {
  return TLS_RNG_RANDOM(TLS_RNG_OBJECT(p_rng), output, output_len);
}

int TlsMbedtlsParsePrivateKey(mbedtls_pk_context* pk, const uint8_t* key, size_t key_size, TlsRngObject* rng) {
  return mbedtls_pk_parse_key(pk, key, key_size, NULL, 0, RngCallback, rng);
}

void TlsMbedtlsConfigureCrypto(mbedtls_ssl_config* conf, TlsRngObject* rng) {
#if defined(MBEDTLS_ECP_RESTARTABLE)
  mbedtls_ecp_set_max_ops(TLS_MBEDTLS_ECP_MAX_OPS);
#endif

  mbedtls_ssl_conf_rng(conf, RngCallback, rng);
}

#endif  // MBEDTLS_VERSION_MAJOR < 4
