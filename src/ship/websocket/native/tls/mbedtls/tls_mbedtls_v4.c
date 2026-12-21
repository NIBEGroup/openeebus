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
 * @brief The parts of the mbedTLS TLS backend for mbedTLS 4, see tls_mbedtls_version.h. Empty with mbedTLS 3.6.
 */

#include <mbedtls/version.h>

#if MBEDTLS_VERSION_MAJOR >= 4

#include <psa/crypto.h>

#include "src/common/eebus_arguments.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_mbedtls_version.h"

int TlsMbedtlsSha1(const uint8_t* input, size_t input_len, uint8_t output[20]) {
  // mbedTLS 4 removed the legacy hash API. The RNG object created PSA already, see TlsMbedtlsConstructRng()
  size_t output_len         = 0;
  const psa_status_t status = psa_hash_compute(PSA_ALG_SHA_1, input, input_len, output, 20, &output_len);
  return ((status == PSA_SUCCESS) && (output_len == 20)) ? 0 : -1;
}

int TlsMbedtlsParsePrivateKey(mbedtls_pk_context* pk, const uint8_t* key, size_t key_size, TlsRngObject* rng) {
  UNUSED(rng);

  return mbedtls_pk_parse_key(pk, key, key_size, NULL, 0);
}

void TlsMbedtlsConfigureCrypto(mbedtls_ssl_config* conf, TlsRngObject* rng) {
  UNUSED(conf);
  UNUSED(rng);

  // mbedTLS 4 draws from PSA and has no RNG callback in the configuration
#if defined(MBEDTLS_ECP_RESTARTABLE)
  psa_interruptible_set_max_ops(TLS_MBEDTLS_ECP_MAX_OPS);
#endif
}

#endif  // MBEDTLS_VERSION_MAJOR >= 4
