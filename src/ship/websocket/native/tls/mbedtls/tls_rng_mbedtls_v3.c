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
 * @brief The random number generator of the mbedTLS backend for mbedTLS 3.6: CTR_DRBG seeded from the entropy pool. See
 *        tls_rng_mbedtls.h. Empty with mbedTLS 4.
 */

#include <mbedtls/version.h>

#if MBEDTLS_VERSION_MAJOR < 4

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>

#include "src/common/eebus_errors.h"
#include "src/common/eebus_mutex/eebus_mutex.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_mbedtls_version.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_rng_mbedtls.h"

/**
 * @brief Entropy in bytes that the platform entropy source has to deliver before mbedTLS counts it as ready.
 *
 * A lower value weakens the seed. Override it with -DTLS_RNG_MBEDTLS_ENTROPY_THRESHOLD=<bytes>.
 */
#ifndef TLS_RNG_MBEDTLS_ENTROPY_THRESHOLD
#define TLS_RNG_MBEDTLS_ENTROPY_THRESHOLD 32
#endif

/**
 * @brief How mbedTLS rates the platform entropy source: MBEDTLS_ENTROPY_SOURCE_STRONG or MBEDTLS_ENTROPY_SOURCE_WEAK.
 *
 * mbedtls_entropy_func() fails unless at least one source is strong, so use WEAK only if mbedTLS has another, strong
 * source of its own. Override it with -DTLS_RNG_MBEDTLS_ENTROPY_SOURCE_STRENGTH=MBEDTLS_ENTROPY_SOURCE_WEAK.
 */
#ifndef TLS_RNG_MBEDTLS_ENTROPY_SOURCE_STRENGTH
#define TLS_RNG_MBEDTLS_ENTROPY_SOURCE_STRENGTH MBEDTLS_ENTROPY_SOURCE_STRONG
#endif

/**
 * @brief One CTR_DRBG generator with its entropy pool. Implements the TLS RNG Interface.
 */
typedef struct TlsRngMbedtls {
  /** Implements the TLS RNG Interface */
  TlsRngObject obj;

  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context ctr_drbg;
  EebusMutexObject* mutex; /**< mbedTLS does not lock the generator, so every use of it is serialized */
} TlsRngMbedtls;

/**
 * @brief TlsRngMbedtls pointer typecast
 */
#define TLS_RNG_MBEDTLS(obj) ((TlsRngMbedtls*)(obj))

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
  TlsRngMbedtls* const self = TLS_RNG_MBEDTLS(rng);

  // Set the "virtual functions table" first, then initialize each member
  TLS_RNG_INTERFACE(self) = &kTlsRngMbedtlsMethods;

  mbedtls_entropy_init(&self->entropy);
  mbedtls_ctr_drbg_init(&self->ctr_drbg);

  self->mutex = EebusMutexCreate();
  if (self->mutex == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  if (entropy_source != NULL) {
    const size_t threshold = TLS_RNG_MBEDTLS_ENTROPY_THRESHOLD;
    const int strength     = TLS_RNG_MBEDTLS_ENTROPY_SOURCE_STRENGTH;

    const int ret = mbedtls_entropy_add_source(&self->entropy, entropy_source, NULL, threshold, strength);
    if (ret != 0) {
      return kEebusErrorInit;
    }
  }

  if (mbedtls_ctr_drbg_seed(&self->ctr_drbg, mbedtls_entropy_func, &self->entropy, NULL, 0) != 0) {
    return kEebusErrorInit;
  }

  return kEebusErrorOk;
}

static void Destruct(TlsRngObject* self) {
  TlsRngMbedtls* const rng = TLS_RNG_MBEDTLS(self);

  mbedtls_ctr_drbg_free(&rng->ctr_drbg);
  mbedtls_entropy_free(&rng->entropy);
  EebusMutexDelete(rng->mutex);
  rng->mutex = NULL;
}

static int Random(TlsRngObject* self, uint8_t* output, size_t output_len) {
  TlsRngMbedtls* const rng = TLS_RNG_MBEDTLS(self);

  EEBUS_MUTEX_LOCK(rng->mutex);
  const int ret = mbedtls_ctr_drbg_random(&rng->ctr_drbg, output, output_len);
  EEBUS_MUTEX_UNLOCK(rng->mutex);
  return ret;
}

#endif  // MBEDTLS_VERSION_MAJOR < 4
