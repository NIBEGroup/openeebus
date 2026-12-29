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
 * @brief What both TLS backends do with the certificate of the peer, see tls_peer.h
 */

#include "src/ship/websocket/native/tls/tls_peer.h"

#include "src/common/string_util.h"
#include "src/ship/tls_certificate/tls_certificate.h"

int TlsPeerReport(const uint8_t* der, size_t der_size, TlsPeerCallback peer_cb, void* peer_ctx) {
  if (peer_cb == NULL) {
    return 0;
  }

  const char* const ski         = TlsCertificateCalcPublicKeySki(der, der_size);
  const char* const fingerprint = TlsCertificateCalcFingerprintSha256(der, der_size);

  int ret = -1;
  if ((ski != NULL) && (fingerprint != NULL)) {
    ret = (peer_cb(ski, fingerprint, peer_ctx) == 0) ? 0 : -1;
  }

  StringDelete((char*)ski);
  StringDelete((char*)fingerprint);

  return ret;
}

bool TlsPeerIsExpected(
    const char* expected_ski,
    const char* expected_fingerprint,
    const char* ski,
    const char* fingerprint
) {
  if (!StringIsEmpty(expected_fingerprint)) {
    return !StringIsEmpty(fingerprint) && StringEqualsIgnoreCase(fingerprint, expected_fingerprint);
  }

  return !StringIsEmpty(expected_ski) && !StringIsEmpty(ski) && StringEqualsIgnoreCase(ski, expected_ski);
}
