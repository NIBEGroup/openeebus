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
 * @brief native outbound Websocket (WSS) client (replaces
 *        websocket_client.h for targets that don't use libwebsockets for
 *        the SHIP transport).
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_CLIENT_NATIVE_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_CLIENT_NATIVE_H_

#include "src/ship/api/tls_certificate_interface.h"
#include "src/ship/api/websocket_interface.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Open an outbound WSS connection over the socket that EebusSocketCreateConnection() makes and the TLS
 * interface.
 *
 * Spawns a background thread that connects, performs the TLS + Websocket
 * upgrade handshake, verifies the peer certificate against
 * @p remote_fingerprint if there is one and against @p remote_ski if not,
 * and then blocks reading frames for the lifetime of the
 * connection. The returned WebsocketObject is usable immediately; @p cb
 * fires with kWebsocketCallbackTypeRead/Error/Close events from that thread.
 *
 * @param uri        Full WSS URI, e.g. "wss://192.168.1.10:4712/ship/".
 * @param address    Address to connect to, NULL to connect to the host of the URI. The Host header is made of the URI
 *                   in either case.
 * @param tls_cert   Our own certificate (DER) + private key (DER).
 * @param remote_ski Expected peer SKI (hex string), may be NULL if a fingerprint is given. Connection is closed
 *                   if the server's cert SKI does not match, unless a fingerprint is given.
 * @param remote_fingerprint Expected SHA-256 fingerprint of the peer certificate (hex string, any case), may be
 *                   NULL. If given it alone decides (SHIP Pairing Service TS 1.0.0, section 10.2) and the connection
 *                   is closed if the fingerprint of the server's cert does not match.
 * @param cb         Message / error / close callback.
 * @param ctx        Caller context forwarded to @p cb.
 * @return           Heap-allocated WebsocketObject, or NULL on failure.
 *                   Caller owns it and must call WebsocketDelete().
 */
WebsocketObject* WebsocketNativeClientOpen(
    const char* uri,
    const char* address,
    const TlsCertificateObject* tls_cert,
    const char* remote_ski,
    const char* remote_fingerprint,
    WebsocketCallback cb,
    void* ctx
);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_CLIENT_NATIVE_H_
