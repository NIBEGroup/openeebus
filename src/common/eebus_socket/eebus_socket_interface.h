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
 * @brief Socket interface of the native Websocket
 *
 * One EebusSocketObject is one TCP socket, connected, accepted or listening, and it keeps its descriptor and whatever
 * else the implementation needs inside. The Websocket server and client and the TLS code reach the network only through
 * it, so the socket implementation (lwIP sockets, POSIX sockets, ...) is chosen when the library is built, see
 * eebus_socket.h. The methods are thread-safe.
 */

#ifndef SRC_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_INTERFACE_H_
#define SRC_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_INTERFACE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/common/eebus_malloc.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Results of the EebusSocketInterface methods. Zero and positive values mean success, see each method.
 */
typedef enum EebusSocketError {
  kEebusSocketErrorFailed    = -1, /**< The operation failed */
  kEebusSocketErrorTryAgain  = -2, /**< Nothing went wrong, but not now: ask again, see each method */
  kEebusSocketErrorConnReset = -3  /**< The peer reset the connection */
} EebusSocketError;

/**
 * @brief Eebus Socket Interface ("virtual functions table" declaration)
 */
typedef struct EebusSocketInterface EebusSocketInterface;

/**
 * @brief Eebus Socket Object type definition ("abstract class", has no members but only a pointer to the "virtual
 * functions table")
 */
typedef struct EebusSocketObject EebusSocketObject;

/**
 * @brief Eebus Socket Interface Structure
 */
struct EebusSocketInterface {
  /** Closes the socket if it is still open. Does not free the object, see EebusSocketDelete(). */
  void (*destruct)(EebusSocketObject* self);

  /**
   * Waits for a connection on a listening socket and gives the accepted, blocking socket in @p client, which the
   * caller owns. A thread that is blocked here is woken by socket_close(), or the implementation waits for a bounded
   * time only, for a system where closing does not wake it, and returns kEebusSocketErrorTryAgain if no connection
   * came: the caller asks again, after it checked whether it has to stop. The same result means that the call was
   * interrupted or that a connection was aborted before it was accepted, so asking again costs nothing.
   * Returns 0 on success, kEebusSocketErrorTryAgain as said or kEebusSocketErrorFailed on failure, also if the
   * socket is closed. A failure can persist, e.g. if the system has no resources left to accept with.
   */
  int (*socket_accept)(EebusSocketObject* self, EebusSocketObject** client);

  /** Makes the socket non-blocking. Returns 0 on success, kEebusSocketErrorFailed on failure. */
  int (*socket_set_nonblock)(EebusSocketObject* self);

  /**
   * Waits until the socket is readable, or also writable if @p wait_write, or until @p timeout_us microseconds have
   * passed. Returns 1 if the socket is ready, 0 on timeout, kEebusSocketErrorFailed on failure.
   */
  int (*socket_wait)(EebusSocketObject* self, bool wait_write, uint32_t timeout_us);

  /**
   * Reads up to @p len bytes. Returns the number of bytes read, 0 if the peer closed the connection,
   * kEebusSocketErrorTryAgain if a non-blocking socket has nothing to read, kEebusSocketErrorConnReset if the
   * connection was reset or kEebusSocketErrorFailed.
   */
  int (*socket_recv)(EebusSocketObject* self, uint8_t* buf, size_t len);

  /**
   * Writes up to @p len bytes. Returns the number of bytes written, kEebusSocketErrorTryAgain if a non-blocking
   * socket cannot take data now, kEebusSocketErrorConnReset if the connection was reset or kEebusSocketErrorFailed.
   */
  int (*socket_send)(EebusSocketObject* self, const uint8_t* buf, size_t len);

  /**
   * Shuts both directions of the socket down without releasing it, which wakes threads that are blocked on it. Call
   * socket_close() afterwards to release the descriptor. Does nothing if the socket is closed.
   */
  void (*socket_shutdown)(EebusSocketObject* self);

  /**
   * Releases the descriptor, which wakes a thread that is blocked in socket_accept(). The object stays valid, and
   * every method then fails or does nothing, until EebusSocketDelete(). Does nothing if the socket is closed.
   */
  void (*socket_close)(EebusSocketObject* self);
};

/**
 * @brief Eebus Socket Object Structure
 */
struct EebusSocketObject {
  const EebusSocketInterface* interface_;
};

/**
 * @brief Eebus Socket pointer typecast
 */
#define EEBUS_SOCKET_OBJECT(obj) ((EebusSocketObject*)(obj))

/**
 * @brief Eebus Socket Interface class pointer typecast
 */
#define EEBUS_SOCKET_INTERFACE(obj) (EEBUS_SOCKET_OBJECT(obj)->interface_)

/**
 * @brief Eebus Socket Destruct caller definition
 */
#define EEBUS_SOCKET_DESTRUCT(obj) (EEBUS_SOCKET_INTERFACE(obj)->destruct(obj))

/**
 * @brief Eebus Socket Accept caller definition
 */
#define EEBUS_SOCKET_ACCEPT(obj, client) (EEBUS_SOCKET_INTERFACE(obj)->socket_accept(obj, client))

/**
 * @brief Eebus Socket Set Nonblock caller definition
 */
#define EEBUS_SOCKET_SET_NONBLOCK(obj) (EEBUS_SOCKET_INTERFACE(obj)->socket_set_nonblock(obj))

/**
 * @brief Eebus Socket Wait caller definition
 */
#define EEBUS_SOCKET_WAIT(obj, wait_write, timeout_us) \
  (EEBUS_SOCKET_INTERFACE(obj)->socket_wait(obj, wait_write, timeout_us))

/**
 * @brief Eebus Socket Recv caller definition
 */
#define EEBUS_SOCKET_RECV(obj, buf, len) (EEBUS_SOCKET_INTERFACE(obj)->socket_recv(obj, buf, len))

/**
 * @brief Eebus Socket Send caller definition
 */
#define EEBUS_SOCKET_SEND(obj, buf, len) (EEBUS_SOCKET_INTERFACE(obj)->socket_send(obj, buf, len))

/**
 * @brief Eebus Socket Shutdown caller definition
 */
#define EEBUS_SOCKET_SHUTDOWN(obj) (EEBUS_SOCKET_INTERFACE(obj)->socket_shutdown(obj))

/**
 * @brief Eebus Socket Close caller definition
 */
#define EEBUS_SOCKET_CLOSE(obj) (EEBUS_SOCKET_INTERFACE(obj)->socket_close(obj))

/**
 * @brief Closes a socket and frees it
 * @param socket Socket to delete, may be NULL
 */
static inline void EebusSocketDelete(EebusSocketObject* socket) {
  if (socket != NULL) {
    EEBUS_SOCKET_DESTRUCT(socket);
    EEBUS_FREE(socket);
  }
}

#ifdef __cplusplus
}
#endif

#endif  // SRC_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_INTERFACE_H_
