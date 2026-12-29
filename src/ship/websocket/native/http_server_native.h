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
 * @brief Native backend addition to http_server.h: HttpServerCreate()/
 *        HttpServerDelete() are declared there (this backend's
 *        http_server_native.c implements HttpServerCreate() for the native
 *        backend); this header only adds HttpServerNativeUnbind(),
 *        which the libwebsockets backend has no equivalent of.
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_HTTP_SERVER_NATIVE_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_HTTP_SERVER_NATIVE_H_

#include "src/ship/api/http_server_interface.h"
#include "src/ship/websocket/http_server.h"
#include "src/ship/websocket/native/websocket_server_native.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Removes @p ws from the connections of @p http_srv. Called by the destructor of WebsocketServerNative.
 *
 * @param http_srv Owning server, may be NULL (the server is gone or the connection was never bound)
 * @param ws Connection that is destructed
 */
void HttpServerNativeUnbind(HttpServerObject* http_srv, WebsocketServerNativeObject* ws);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_HTTP_SERVER_NATIVE_H_
