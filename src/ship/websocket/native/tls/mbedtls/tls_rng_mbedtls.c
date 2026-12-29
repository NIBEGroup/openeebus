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
 * @brief The random number generator of the mbedTLS backend, see tls_rng_mbedtls.h. The generator itself is in
 *        tls_rng_mbedtls_v3.c and tls_rng_mbedtls_v4.c, see tls_mbedtls_version.h.
 */

#include "src/ship/websocket/native/tls/mbedtls/tls_rng_mbedtls.h"

#include "src/common/eebus_errors.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_mbedtls_version.h"

TlsRngObject* TlsRngMbedtlsCreate(TlsRngEntropySource entropy_source) {
  TlsRngObject* const rng = (TlsRngObject*)EEBUS_MALLOC(TlsMbedtlsGetRngSize());
  if (rng == NULL) {
    return NULL;
  }

  if (TlsMbedtlsConstructRng(rng, entropy_source) != kEebusErrorOk) {
    TlsRngMbedtlsDelete(rng);
    return NULL;
  }

  return rng;
}

static TlsRngObject* volatile tls_rng_instance = NULL;

int TlsMbedtlsRngInit(TlsRngObject* rng) {
  if ((rng == NULL) || (tls_rng_instance != NULL)) {
    return -1;
  }

  tls_rng_instance = rng;
  return 0;
}

void TlsMbedtlsRngDeinit(void) {
  TlsRngObject* const rng = tls_rng_instance;
  tls_rng_instance        = NULL;

  TlsRngMbedtlsDelete(rng);
}

TlsRngObject* TlsMbedtlsRngGet(void) {
  return tls_rng_instance;
}
