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
 * @brief The functions that the native Websocket server and client make their sockets with
 *
 * They are defined by one of the socket backends of the library (lwIP, POSIX or Winsock sockets), which the build
 * selects with OPTION_NATIVE_SOCKET, like it selects the thread, mutex and queue wrappers of src/common. With
 * OPTION_NATIVE_SOCKET=EXTERNAL the library defines none of them and the application provides both, with its own
 * EebusSocketObject. The functions have to be thread-safe.
 */

#ifndef SRC_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_H_
#define SRC_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_H_

#include "src/common/eebus_socket/eebus_socket_interface.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Connects a TCP socket to a host, giving up after @p timeout_ms
 * @param host Host name or IPv4 address in dotted-decimal notation
 * @param port Port to connect to
 * @param timeout_ms Time after which the attempt is given up
 * @param abort_cb Polled about every 100 ms while connecting, a non-zero result aborts the attempt. Can be NULL.
 * @param abort_ctx Passed to @p abort_cb
 * @return The connected, blocking socket, which the caller owns and deletes with EebusSocketDelete(), or NULL on
 *         failure
 */
EebusSocketObject* EebusSocketCreateConnection(
    const char* host,
    uint16_t port,
    uint32_t timeout_ms,
    int (*abort_cb)(void* ctx),
    void* abort_ctx
);

/**
 * @brief Creates a listening TCP socket on all interfaces
 * @param port Port to listen on
 * @return The listening socket, which the caller owns and deletes with EebusSocketDelete(), or NULL on failure
 */
EebusSocketObject* EebusSocketCreateListener(uint16_t port);

#ifdef __cplusplus
}
#endif

#endif  // SRC_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_H_
