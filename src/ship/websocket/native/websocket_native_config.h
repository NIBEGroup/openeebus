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
 * @brief Tunable limits of the native Websocket backend.
 *
 * Every value can be overridden with a compile definition, for example
 * -DEEBUS_NATIVE_MAX_CONCURRENT_HANDSHAKES=3. The defaults depend on the platform: the embedded ones (lwIP sockets)
 * are sized for a small heap, the desktop ones (POSIX and Winsock sockets) have no such limit.
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_NATIVE_CONFIG_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_NATIVE_CONFIG_H_

#if defined(EEBUS_NATIVE_SOCKET_POSIX) || defined(EEBUS_NATIVE_SOCKET_WINSOCK)
#define EEBUS_NATIVE_DEFAULT_MAX_CONCURRENT_HANDSHAKES 4
#define EEBUS_NATIVE_DEFAULT_LISTEN_BACKLOG 8
#else
#define EEBUS_NATIVE_DEFAULT_MAX_CONCURRENT_HANDSHAKES 2
#define EEBUS_NATIVE_DEFAULT_LISTEN_BACKLOG 4
#endif

/**
 * Upper bound on the inbound connections that are in their TLS handshake at once. Each one holds a full TLS context
 * and a thread, so it bounds memory and stack use. It is not an admission control policy: there is no queue.
 */
#ifndef EEBUS_NATIVE_MAX_CONCURRENT_HANDSHAKES
#define EEBUS_NATIVE_MAX_CONCURRENT_HANDSHAKES EEBUS_NATIVE_DEFAULT_MAX_CONCURRENT_HANDSHAKES
#endif

/**
 * Time in milliseconds that an inbound connection has for its whole handshake: the TLS handshake and the Websocket
 * upgrade. A peer that is slower, or that stops sending, is dropped, so that it cannot hold one of the
 * EEBUS_NATIVE_MAX_CONCURRENT_HANDSHAKES slots for good. It has to be well above the longest handshake of a peer in
 * time (measured ~2.3s of computation for an RSA-2048 peer certificate on the AT91SAM9261).
 */
#ifndef EEBUS_NATIVE_HANDSHAKE_TIMEOUT_MS
#define EEBUS_NATIVE_HANDSHAKE_TIMEOUT_MS 15000u
#endif

/** Backlog of the listening socket. */
#ifndef EEBUS_NATIVE_LISTEN_BACKLOG
#define EEBUS_NATIVE_LISTEN_BACKLOG EEBUS_NATIVE_DEFAULT_LISTEN_BACKLOG
#endif

/** Stack size in bytes of the thread of an outbound connection (TLS client handshake, then the connection loop). */
#ifndef EEBUS_NATIVE_WS_CLIENT_STACK_SIZE
#define EEBUS_NATIVE_WS_CLIENT_STACK_SIZE 4096
#endif

/** Stack size in bytes of the thread of an inbound connection (TLS server handshake, then the connection loop). */
#ifndef EEBUS_NATIVE_WS_SERVER_STACK_SIZE
#define EEBUS_NATIVE_WS_SERVER_STACK_SIZE 4096
#endif

/** Stack size in bytes of the accept thread. It does not run the handshake, the connection thread does. */
#ifndef EEBUS_NATIVE_HTTP_ACCEPT_STACK_SIZE
#define EEBUS_NATIVE_HTTP_ACCEPT_STACK_SIZE 3072
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_NATIVE_CONFIG_H_
