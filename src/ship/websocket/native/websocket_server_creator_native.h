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
 * @brief Websocket Creator wrapper for a connection of the native inbound WSS server (websocket_server_native.c).
 *        Mirrors the shared websocket_client_creator.h (implemented for this backend by
 *        websocket_client_creator_native.c) for the outbound client.
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_SERVER_CREATOR_NATIVE_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_SERVER_CREATOR_NATIVE_H_

#include "src/ship/api/websocket_creator_interface.h"
#include "src/ship/websocket/native/websocket_server_native.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Wraps an already TLS/HTTP-upgraded inbound connection in a WebsocketCreatorObject, for handing to the
 *        connection's callback with kWebsocketServerEventEstablished.
 *
 * @param ws Fully handshaken connection. The creator does not own it: the HTTP server keeps it in its list until the
 *        SHIP layer takes it over with create_websocket(), which returns it as the WebsocketObject. If
 *        create_websocket() is never called, the server deletes the connection.
 * @return Heap-allocated WebsocketCreatorObject, or NULL on failure.
 */
WebsocketCreatorObject* WebsocketNativeServerCreatorCreate(WebsocketServerNativeObject* ws);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_SERVER_CREATOR_NATIVE_H_
