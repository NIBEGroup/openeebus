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
 * @brief Stubs of the TLS certificate functions that the lws Websocket uses to read the peer identity. The functions
 *        are declared in src/ship/tls_certificate/tls_certificate.h
 */

#include <stddef.h>
#include <stdint.h>

#include "src/common/eebus_arguments.h"

const char* TlsCertificateCalcFingerprintSha256(const uint8_t* cert, size_t size) {
  UNUSED(cert);
  UNUSED(size);

  return NULL;
}

const char* TlsCertificateCalcPublicKeySki(const uint8_t* cert, size_t size) {
  UNUSED(cert);
  UNUSED(size);

  return NULL;
}
