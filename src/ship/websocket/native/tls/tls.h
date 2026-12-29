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
 * @brief Factory of the TLS connections of the native Websocket and the crypto helpers of its upgrade handshake
 *
 * A TLS connection is an EebusSocketObject that wraps the socket it runs on: the Websocket code reads and writes it
 * like a plain socket and does not know that the data is encrypted. The TLS library behind it is the one that is
 * linked: tls_mbedtls.c or tls_openssl.c provides the functions.
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_TLS_TLS_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_TLS_TLS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/common/eebus_socket/eebus_socket_interface.h"
#include "src/ship/api/tls_certificate_interface.h"

/**
 * @brief Called with the identity of the peer in the middle of the TLS handshake, see TlsConnect()
 * @param ski SKI of the peer, valid only during the call
 * @param fingerprint SHA-256 fingerprint of the certificate of the peer (uppercase hex), valid only during the call
 * @param ctx Context passed to TlsConnect()
 * @return 0 to continue the handshake, non-zero to abort it
 */
typedef int (*TlsPeerCallback)(const char* ski, const char* fingerprint, void* ctx);

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Runs the TLS handshake on a connected socket, as a TLS client or server, and wraps the socket in a TLS
 *        connection. Peer verification is optional because SHIP checks the SKI out of band.
 *
 * The socket methods of the TLS connection work on the decrypted data: socket_recv() and socket_send() return what the
 * plain socket does, socket_wait() also reports data that was decrypted but not read yet, and socket_set_nonblock(),
 * socket_shutdown() and socket_close() act on the wrapped socket. socket_accept() always fails. There is no TLS close
 * alert, socket_close() just closes the socket.
 *
 * @param socket Connected or accepted, blocking socket. On success the TLS connection owns it and deletes it with
 *        EebusSocketDelete() of the connection. On failure it still belongs to the caller. It can be shut down from
 *        another thread while the handshake runs, which ends the handshake with a failure.
 * @param tls_cert Own certificate and private key. It is only used within the call.
 * @param is_server_role true to run a TLS server, false for a TLS client
 * @param peer_cb If not NULL, receives the peer's SKI and certificate fingerprint (valid only during the call) and
 *        @p peer_ctx as soon as the peer's certificate arrives, in the middle of the handshake. A non-zero result
 *        aborts the handshake, as does a certificate whose SKI or fingerprint cannot be computed. The SKI is not yet
 *        proven to belong to the peer, the handshake that completes proves it.
 * @param peer_ctx Passed to @p peer_cb
 * @param cancel If not NULL and the backend can pause long computations (restartable ECC in mbedTLS, TLS client only),
 *        *cancel is checked between the steps and the handshake stops with a failure once it is true
 * @return The TLS connection, which the caller owns and deletes with EebusSocketDelete(), or NULL if memory
 *         allocation, the setup or the handshake failed
 */
EebusSocketObject* TlsConnect(
    EebusSocketObject* socket,
    const TlsCertificateObject* tls_cert,
    bool is_server_role,
    TlsPeerCallback peer_cb,
    void* peer_ctx,
    const volatile bool* cancel
);

/**
 * @brief Computes the SHA-1 digest of the input, which the Websocket upgrade needs (RFC 6455) and which comes from the
 *        same crypto library as the TLS.
 * @param input Data to hash
 * @param input_len Size of @p input
 * @param[out] output Receives the digest
 * @return 0 on success, a non-zero value otherwise
 */
int TlsSha1(const uint8_t* input, size_t input_len, uint8_t output[20]);

/**
 * @brief Encodes the input as base64 and NUL-terminates it if there is room.
 * @param[out] dst Receives the encoded text
 * @param dst_size Size of @p dst
 * @param[out] out_len Length of the encoded text without the NUL
 * @param src Data to encode
 * @param src_len Size of @p src
 * @return 0 on success, a non-zero value otherwise, including a @p dst_size that is too small
 */
int TlsBase64Encode(char* dst, size_t dst_size, size_t* out_len, const uint8_t* src, size_t src_len);

/**
 * @brief Fills the output with random bytes, for the Websocket masking key and handshake key. Thread-safe.
 * @param[out] output Receives the random bytes
 * @param output_len Number of bytes
 * @return 0 on success, a non-zero value otherwise
 */
int TlsRandom(uint8_t* output, size_t output_len);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_TLS_TLS_H_
