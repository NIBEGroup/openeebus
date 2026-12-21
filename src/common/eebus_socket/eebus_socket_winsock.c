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
 * @brief The sockets of the native Websocket backend on Winsock (Windows)
 *
 * IPv4 only, like the lwIP and POSIX sockets. Link ws2_32. Winsock is started (WSAStartup()) when the first socket is
 * made, and never cleaned up (WSACleanup()): the process end releases it.
 */

#include "src/common/eebus_socket/eebus_socket.h"
#include "src/ship/websocket/native/websocket_native_config.h"

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

// winsock2.h has to come before windows.h
#include <winsock2.h>
#include <ws2tcpip.h>

#include <windows.h>

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"

typedef struct EebusSocketWinsock {
  /** Implements the EebusSocket Interface */
  EebusSocketObject obj;

  SOCKET sock; /**< The socket handle, INVALID_SOCKET once it is closed */
} EebusSocketWinsock;

#define EEBUS_SOCKET_WINSOCK(obj) ((EebusSocketWinsock*)(obj))

static const int kListenBacklog = EEBUS_NATIVE_LISTEN_BACKLOG;

// The longest time between two polls of the abort callback while connecting
static const uint32_t kAbortPollMs = 100;

// The longest time that Accept() waits for a connection before it returns, so that the caller can stop it. The close
// of a listening socket does not reliably wake a thread that waits in accept()
static const uint32_t kAcceptPollMs = 100;

static const uint32_t kUsPerMs = 1000;
static const uint32_t kUsPerS  = 1000000;

static void Destruct(EebusSocketObject* self);
static int Accept(EebusSocketObject* self, EebusSocketObject** client);
static int SetNonblock(EebusSocketObject* self);
static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us);
static int Recv(EebusSocketObject* self, uint8_t* buf, size_t len);
static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len);
static void Shutdown(EebusSocketObject* self);
static void Close(EebusSocketObject* self);

static const EebusSocketInterface kEebusSocketWinsockMethods = {
    .destruct            = Destruct,
    .socket_accept       = Accept,
    .socket_set_nonblock = SetNonblock,
    .socket_wait         = Wait,
    .socket_recv         = Recv,
    .socket_send         = Send,
    .socket_shutdown     = Shutdown,
    .socket_close        = Close,
};

static INIT_ONCE winsock_init_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK WinsockStartup(PINIT_ONCE once, PVOID param, PVOID* context) {
  UNUSED(once);
  UNUSED(param);
  UNUSED(context);

  WSADATA data;
  return (WSAStartup(MAKEWORD(2, 2), &data) == 0) ? TRUE : FALSE;
}

// Starts Winsock once, for all the threads. Returns 0 on success.
static int WinsockInit(void) {
  return InitOnceExecuteOnce(&winsock_init_once, WinsockStartup, NULL, NULL) ? 0 : kEebusSocketErrorFailed;
}

static EebusError EebusSocketWinsockConstruct(EebusSocketWinsock* self, SOCKET sock);

EebusError EebusSocketWinsockConstruct(EebusSocketWinsock* self, SOCKET sock) {
  // Override "virtual functions table"
  EEBUS_SOCKET_INTERFACE(self) = &kEebusSocketWinsockMethods;

  self->sock = sock;

  return kEebusErrorOk;
}

// Wraps the socket handle in a socket object, which owns it from now on. Returns NULL, leaving the handle to the
// caller, if memory allocation failed.
static EebusSocketObject* SocketCreate(SOCKET sock) {
  EebusSocketWinsock* const self = (EebusSocketWinsock*)EEBUS_MALLOC(sizeof(EebusSocketWinsock));
  if (self == NULL) {
    return NULL;
  }

  const EebusError err = EebusSocketWinsockConstruct(self, sock);
  if (err != kEebusErrorOk) {
    // Not EebusSocketDelete(): it would close the handle, which stays with the caller
    EEBUS_FREE(self);
    return NULL;
  }

  return EEBUS_SOCKET_OBJECT(self);
}

static int SetBlocking(SOCKET sock, bool is_blocking) {
  u_long non_blocking = is_blocking ? 0 : 1;
  return ioctlsocket(sock, FIONBIO, &non_blocking);
}

// Wraps after about 49 days, so callers only use the difference of two readings
static uint32_t NowMs(void) {
  return (uint32_t)GetTickCount64();
}

// Waits until the socket is readable if is_read_wanted, writable if is_write_wanted, or has an error if
// is_error_wanted, or until the timeout. A failed non-blocking connect is reported as an error, not as writable.
static int
SelectSocket(SOCKET sock, bool is_read_wanted, bool is_write_wanted, bool is_error_wanted, uint32_t timeout_us) {
  fd_set read_set;
  fd_set write_set;
  fd_set error_set;
  FD_ZERO(&read_set);
  FD_ZERO(&write_set);
  FD_ZERO(&error_set);
  FD_SET(sock, &read_set);
  FD_SET(sock, &write_set);
  FD_SET(sock, &error_set);

  const struct timeval timeout = {.tv_sec = (long)(timeout_us / kUsPerS), .tv_usec = (long)(timeout_us % kUsPerS)};

  // The first argument is ignored by Winsock. An empty set must be NULL, select() fails if all of them are empty.
  const int ready = select(
      0,
      is_read_wanted ? &read_set : NULL,
      is_write_wanted ? &write_set : NULL,
      is_error_wanted ? &error_set : NULL,
      &timeout
  );
  if (ready == SOCKET_ERROR) {
    return kEebusSocketErrorFailed;
  }

  return (ready > 0) ? 1 : 0;
}

static int WaitFd(SOCKET sock, bool is_read_wanted, bool is_write_wanted, uint32_t timeout_us) {
  return SelectSocket(sock, is_read_wanted, is_write_wanted, false, timeout_us);
}

// Resolves a host name or a dotted-decimal address
static int ResolveIpv4(const char* host, uint16_t port, struct sockaddr_in* addr) {
  struct addrinfo hints;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family   = AF_INET;
  hints.ai_socktype = SOCK_STREAM;

  struct addrinfo* result = NULL;
  if ((getaddrinfo(host, NULL, &hints, &result) != 0) || (result == NULL)) {
    return kEebusSocketErrorFailed;
  }

  int err = kEebusSocketErrorFailed;
  if ((result->ai_family == AF_INET) && ((size_t)result->ai_addrlen >= sizeof(*addr))) {
    memcpy(addr, result->ai_addr, sizeof(*addr));
    addr->sin_port = htons(port);
    err            = 0;
  }

  freeaddrinfo(result);
  return err;
}

static int WaitConnected(SOCKET sock, uint32_t timeout_ms, int (*abort_cb)(void*), void* abort_ctx) {
  const uint32_t start = NowMs();

  for (;;) {
    if ((abort_cb != NULL) && (abort_cb(abort_ctx) != 0)) {
      return kEebusSocketErrorFailed;
    }

    const uint32_t elapsed = NowMs() - start;
    if (elapsed >= timeout_ms) {
      return kEebusSocketErrorFailed;
    }

    const uint32_t left_ms = timeout_ms - elapsed;
    const uint32_t wait_us = ((left_ms < kAbortPollMs) ? left_ms : kAbortPollMs) * kUsPerMs;

    const int ready = SelectSocket(sock, false, true, true, wait_us);
    if (ready < 0) {
      return ready;
    }

    if (ready > 0) {
      // The socket is writable when the connect succeeded, and has an error when it failed
      int socket_err = 0;
      int err_len    = (int)sizeof(socket_err);
      if ((getsockopt(sock, SOL_SOCKET, SO_ERROR, (char*)&socket_err, &err_len) != 0) || (socket_err != 0)) {
        return kEebusSocketErrorFailed;
      }

      return 0;
    }
  }
}

static int ConnectWithTimeout(
    SOCKET sock,
    const struct sockaddr_in* addr,
    uint32_t timeout_ms,
    int (*abort_cb)(void*),
    void* abort_ctx
) {
  if (SetBlocking(sock, false) != 0) {
    return kEebusSocketErrorFailed;
  }

  if (connect(sock, (const struct sockaddr*)addr, (int)sizeof(*addr)) != 0) {
    // A non-blocking connect that is still in progress fails with WSAEWOULDBLOCK
    const int err = WSAGetLastError();
    if ((err != WSAEWOULDBLOCK) && (err != WSAEINPROGRESS) && (err != WSAEINTR)) {
      return kEebusSocketErrorFailed;
    }

    const int wait_err = WaitConnected(sock, timeout_ms, abort_cb, abort_ctx);
    if (wait_err != 0) {
      return wait_err;
    }
  }

  return (SetBlocking(sock, true) == 0) ? 0 : kEebusSocketErrorFailed;
}

EebusSocketObject* EebusSocketCreateConnection(
    const char* host,
    uint16_t port,
    uint32_t timeout_ms,
    int (*abort_cb)(void*),
    void* abort_ctx
) {
  if (host == NULL || (WinsockInit() != 0)) {
    return NULL;
  }

  struct sockaddr_in addr;
  if (ResolveIpv4(host, port, &addr) != 0) {
    return NULL;
  }

  const SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (sock == INVALID_SOCKET) {
    return NULL;
  }

  if (ConnectWithTimeout(sock, &addr, timeout_ms, abort_cb, abort_ctx) != 0) {
    (void)closesocket(sock);
    return NULL;
  }

  EebusSocketObject* const socket_obj = SocketCreate(sock);
  if (socket_obj == NULL) {
    (void)closesocket(sock);
  }

  return socket_obj;
}

EebusSocketObject* EebusSocketCreateListener(uint16_t port) {
  if (WinsockInit() != 0) {
    return NULL;
  }

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family      = AF_INET;
  addr.sin_port        = htons(port);
  addr.sin_addr.s_addr = htonl(INADDR_ANY);

  const SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (sock == INVALID_SOCKET) {
    return NULL;
  }

  // Not SO_REUSEADDR, which on Windows lets another process bind the same port. This one keeps the port to the
  // server, and Windows lets a restarted server bind while the connections of its previous run are in TIME_WAIT.
  const int enable = 1;
  if ((setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&enable, (int)sizeof(enable)) != 0)
      || (bind(sock, (const struct sockaddr*)&addr, (int)sizeof(addr)) != 0) || (listen(sock, kListenBacklog) != 0)) {
    (void)closesocket(sock);
    return NULL;
  }

  EebusSocketObject* const socket_obj = SocketCreate(sock);
  if (socket_obj == NULL) {
    (void)closesocket(sock);
  }

  return socket_obj;
}

static void Destruct(EebusSocketObject* self) {
  Close(self);
}

static int Accept(EebusSocketObject* self, EebusSocketObject** client) {
  // Read once: Close() may reset it from another thread while this one is waiting
  const SOCKET listen_sock = EEBUS_SOCKET_WINSOCK(self)->sock;
  if ((listen_sock == INVALID_SOCKET) || (client == NULL)) {
    return kEebusSocketErrorFailed;
  }

  // Closing the listening socket does not reliably wake a thread in accept(), so the wait is bounded and the caller
  // asks again
  const int ready = WaitFd(listen_sock, true, false, kAcceptPollMs * kUsPerMs);
  if (ready < 0) {
    return kEebusSocketErrorFailed;
  }

  if (ready == 0) {
    return kEebusSocketErrorTryAgain;
  }

  const SOCKET sock = accept(listen_sock, NULL, NULL);
  if (sock == INVALID_SOCKET) {
    // No connection to take now, or one that died before it was accepted: the caller asks again
    const int err = WSAGetLastError();

    const bool is_transient
        = (err == WSAEWOULDBLOCK) || (err == WSAEINTR) || (err == WSAECONNRESET) || (err == WSAECONNABORTED);
    return is_transient ? kEebusSocketErrorTryAgain : kEebusSocketErrorFailed;
  }

  // The accepted socket is blocking, as the interface says, whatever the listening socket gave it
  if (SetBlocking(sock, true) != 0) {
    (void)closesocket(sock);
    return kEebusSocketErrorFailed;
  }

  *client = SocketCreate(sock);
  if (*client == NULL) {
    (void)closesocket(sock);
    return kEebusSocketErrorFailed;
  }

  return 0;
}

static int SetNonblock(EebusSocketObject* self) {
  const SOCKET sock = EEBUS_SOCKET_WINSOCK(self)->sock;
  if (sock == INVALID_SOCKET) {
    return kEebusSocketErrorFailed;
  }

  return (SetBlocking(sock, false) == 0) ? 0 : kEebusSocketErrorFailed;
}

static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us) {
  const SOCKET sock = EEBUS_SOCKET_WINSOCK(self)->sock;
  if (sock == INVALID_SOCKET) {
    return kEebusSocketErrorFailed;
  }

  // The socket is always waited on for incoming data, and for room to write only if the caller has data to write
  return WaitFd(sock, true, wait_write, timeout_us);
}

// Maps the Winsock error of a failed read or write to a EebusSocketError
static int ToSocketError(int err) {
  if ((err == WSAEWOULDBLOCK) || (err == WSAEINTR)) {
    return kEebusSocketErrorTryAgain;
  }

  if ((err == WSAECONNRESET) || (err == WSAECONNABORTED) || (err == WSAESHUTDOWN)) {
    return kEebusSocketErrorConnReset;
  }

  return kEebusSocketErrorFailed;
}

static int Recv(EebusSocketObject* self, uint8_t* buf, size_t len) {
  const SOCKET sock = EEBUS_SOCKET_WINSOCK(self)->sock;
  if (sock == INVALID_SOCKET) {
    return kEebusSocketErrorFailed;
  }

  // Winsock takes an int length, a shorter read is fine
  const int chunk    = (len > (size_t)INT_MAX) ? INT_MAX : (int)len;
  const int received = recv(sock, (char*)buf, chunk, 0);
  return (received != SOCKET_ERROR) ? received : ToSocketError(WSAGetLastError());
}

static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len) {
  const SOCKET sock = EEBUS_SOCKET_WINSOCK(self)->sock;
  if (sock == INVALID_SOCKET) {
    return kEebusSocketErrorFailed;
  }

  const int chunk = (len > (size_t)INT_MAX) ? INT_MAX : (int)len;
  const int sent  = send(sock, (const char*)buf, chunk, 0);
  return (sent != SOCKET_ERROR) ? sent : ToSocketError(WSAGetLastError());
}

static void Shutdown(EebusSocketObject* self) {
  const SOCKET sock = EEBUS_SOCKET_WINSOCK(self)->sock;
  if (sock != INVALID_SOCKET) {
    // A socket that is not connected (any more) reports an error, but it has nothing left to wake up
    (void)shutdown(sock, SD_BOTH);
  }
}

static void Close(EebusSocketObject* self) {
  EebusSocketWinsock* const winsock_socket_obj = EEBUS_SOCKET_WINSOCK(self);

  const SOCKET sock = winsock_socket_obj->sock;
  if (sock != INVALID_SOCKET) {
    // The handle is gone whether or not closesocket() reports an error, so there is nothing to do about a failure
    (void)closesocket(sock);
    winsock_socket_obj->sock = INVALID_SOCKET;
  }
}
