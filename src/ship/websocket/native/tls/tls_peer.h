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
 * @brief What both TLS backends do with the certificate of the peer, and how a connecting client decides whether the
 *        peer is the expected one
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_TLS_TLS_PEER_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_TLS_TLS_PEER_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/ship/websocket/native/tls/tls.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Derives the SKI and the SHA-256 fingerprint of a certificate and hands them to the peer callback
 * @param der DER encoding of the certificate of the peer (the leaf)
 * @param der_size Size of @p der
 * @param peer_cb Callback to report to, if NULL nothing is derived and the peer is accepted
 * @param peer_ctx Passed to @p peer_cb
 * @return 0 if the peer is to be accepted, -1 if the SKI or the fingerprint cannot be derived (the peer cannot be
 *         checked, so the handshake has to fail) or if the callback refused the peer
 */
int TlsPeerReport(const uint8_t* der, size_t der_size, TlsPeerCallback peer_cb, void* peer_ctx);

/**
 * @brief Tells whether the peer that a client connected to is the one it expects. Same rule as the other WebSocket
 *        backend: when a fingerprint is expected it alone decides (SHIP Pairing Service TS 1.0.0, section 10.2),
 *        otherwise the SKI does. Hex digits are compared without regard to case.
 * @param expected_ski SKI that is expected, may be NULL or empty
 * @param expected_fingerprint Certificate fingerprint that is expected, may be NULL or empty
 * @param ski SKI of the peer, may be NULL
 * @param fingerprint Certificate fingerprint of the peer, may be NULL
 * @return true if the peer is the expected one, false if it is not or if nothing is expected
 */
bool TlsPeerIsExpected(
    const char* expected_ski,
    const char* expected_fingerprint,
    const char* ski,
    const char* fingerprint
);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_TLS_TLS_PEER_H_
