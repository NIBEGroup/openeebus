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
 * @brief Server role of the native Websocket: one accepted and upgraded inbound connection (see
 *        http_server_native.c for the listening side). Derives from WebsocketNative, see websocket_native.h.
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_SERVER_NATIVE_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_SERVER_NATIVE_H_

#include <stdbool.h>

#include "src/common/eebus_errors.h"
#include "src/common/eebus_socket/eebus_socket.h"
#include "src/ship/api/http_server_interface.h"
#include "src/ship/api/tls_certificate_interface.h"
#include "src/ship/api/websocket_interface.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct WebsocketServerNativeObject WebsocketServerNativeObject;

struct WebsocketServerNativeObject {
  /** Implements the Websocket Interface */
  WebsocketObject obj;
};

#define WEBSOCKET_SERVER_NATIVE_OBJECT(obj) ((WebsocketServerNativeObject*)(obj))

/**
 * @brief Creates a server connection for an accepted socket. Nothing runs until WebsocketServerNativeStart().
 * @param http_srv Owning server
 * @param client_socket Accepted socket, owned by the connection from now on (released by the websocket destructor, see
 *        WebsocketDelete()). If the call fails the caller still owns it.
 * @param tls_cert Server certificate
 * @param cb Called with the handshake events of this connection
 * @param ctx Passed to cb
 * @return The connection, or NULL if it could not be allocated
 */
WebsocketServerNativeObject* WebsocketServerNativeCreate(
    HttpServerObject* http_srv,
    EebusSocketObject* client_socket,
    const TlsCertificateObject* tls_cert,
    WebsocketServerCallbackType cb,
    void* ctx
);

/**
 * @brief Starts the connection thread. It runs the TLS handshake and the HTTP upgrade, reports them through the
 *        callback given to WebsocketServerNativeCreate(), and then reads and writes the established connection.
 *        If the thread ends before the connection was handed over, the connection is marked abandoned, see
 *        WebsocketServerNativeIsAbandoned(), and the server deletes it.
 * @param self Connection created by WebsocketServerNativeCreate()
 * @return kEebusErrorOk, or kEebusErrorThread if the thread could not be created
 */
EebusError WebsocketServerNativeStart(WebsocketServerNativeObject* self);

/**
 * @brief Hands the connection over to the SHIP layer: sets the callback for read, error and close events. Called by the
 *        websocket creator from within the established callback.
 * @param self Connection
 * @param cb Callback for read, error and close events
 * @param ctx Passed to cb
 * @return @p self as a WebsocketObject
 */
WebsocketObject* WebsocketServerNativeAttach(WebsocketServerNativeObject* self, WebsocketCallback cb, void* ctx);

/**
 * @brief Tells the connection that its owning server is gone, so that the destructor does not call back into it.
 * @param self Connection
 */
void WebsocketServerNativeUnbindServer(WebsocketServerNativeObject* self);

/**
 * @brief Tells whether the peer of the connection has the SKI, as far as the TLS handshake has got.
 * @param self Connection
 * @param ski SKI to compare with, without regard to case
 * @return true if the handshake has got the certificate of the peer and its SKI is @p ski
 */
bool WebsocketServerNativeHasPeerSki(const WebsocketServerNativeObject* self, const char* ski);

/**
 * @brief Gets the SHA-256 fingerprint of the certificate that the peer of the connection presented, as uppercase hex.
 * @param self Connection
 * @return The fingerprint, valid for as long as the connection, or NULL if the TLS handshake has not got the
 *         certificate yet. The server copies it under its mutex, see HttpServerNative.
 */
const char* WebsocketServerNativeGetPeerFingerprint(const WebsocketServerNativeObject* self);

/**
 * @brief Tells whether the SHIP layer took the connection over, see WebsocketServerNativeAttach().
 * @param self Connection
 * @return true if the connection was attached, false while it is still in its handshake
 */
bool WebsocketServerNativeIsAttached(const WebsocketServerNativeObject* self);

/**
 * @brief Tells whether the connection thread ended without a hand-over, so that the server must delete the connection.
 * @param self Connection
 * @return true if the connection was abandoned
 */
bool WebsocketServerNativeIsAbandoned(const WebsocketServerNativeObject* self);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_SERVER_NATIVE_H_
