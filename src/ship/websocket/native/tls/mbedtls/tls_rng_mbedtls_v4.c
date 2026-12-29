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
 * @brief The random number generator of the mbedTLS backend for mbedTLS 4: the PSA random generator. See
 *        tls_rng_mbedtls.h. Empty with mbedTLS 3.6.
 */

#include <mbedtls/version.h>

#if MBEDTLS_VERSION_MAJOR >= 4

#include <psa/crypto.h>

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_errors.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_mbedtls_version.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_rng_mbedtls.h"

/**
 * @brief The PSA random generator of mbedTLS 4. It has no state of its own: PSA owns the generator and its entropy.
 */
typedef struct TlsRngMbedtls {
  /** Implements the TLS RNG Interface */
  TlsRngObject obj;
} TlsRngMbedtls;

static void Destruct(TlsRngObject* self);
static int Random(TlsRngObject* self, uint8_t* output, size_t output_len);

static const TlsRngInterface kTlsRngMbedtlsMethods = {
    .destruct = Destruct,
    .random   = Random,
};

size_t TlsMbedtlsGetRngSize(void) {
  return sizeof(TlsRngMbedtls);
}

EebusError TlsMbedtlsConstructRng(TlsRngObject* rng, TlsRngEntropySource entropy_source) {
  // The entropy of mbedTLS 4 is defined by the firmware at build time, see tls_rng_mbedtls.h
  UNUSED(entropy_source);

  TLS_RNG_INTERFACE(rng) = &kTlsRngMbedtlsMethods;

  // Idempotent, and the TLS code needs PSA initialized whoever does it
  return (psa_crypto_init() == PSA_SUCCESS) ? kEebusErrorOk : kEebusErrorInit;
}

// PSA stays initialized: other code of the firmware may use it
static void Destruct(TlsRngObject* self) {
  UNUSED(self);
}

static int Random(TlsRngObject* self, uint8_t* output, size_t output_len) {
  UNUSED(self);

  return (psa_generate_random(output, output_len) == PSA_SUCCESS) ? 0 : -1;
}

#endif  // MBEDTLS_VERSION_MAJOR >= 4
