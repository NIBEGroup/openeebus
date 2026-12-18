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
 * @brief The sockets of the native Websocket backend on lwIP sockets
 *
 * This backend needs these lwIP options:
 * - LWIP_SOCKET, LWIP_DNS and, for a ".local" host name, LWIP_DNS_SUPPORT_MDNS_QUERIES
 * - LWIP_SO_REUSE: the listening socket sets SO_REUSEADDR, so that the server can restart while connections of its
 *   previous run are still in TIME_WAIT, and fails without it
 * - LWIP_NETCONN_FULLDUPLEX: a thread can shut a connection down while another thread is blocked reading it
 * - LWIP_TIMEVAL_PRIVATE 0 and the port's arch/cc.h including <sys/time.h> and <sys/select.h>, as it uses
 *   struct timeval and fd_set
 *
 * It reads the errno of a failed socket call as lwIP sets it: from the C library by default. A port that keeps errno
 * elsewhere, e.g. in a thread local storage slot, defines EEBUS_SOCKET_LWIP_GET_ERRNO as the name of the function that
 * returns it, e.g. -DEEBUS_SOCKET_LWIP_GET_ERRNO=sys_arch_errno, and without it every would-block or connection reset
 * reads as a failure.
 */

#include "src/common/eebus_socket/eebus_socket.h"
#include "src/ship/websocket/native/websocket_native_config.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <lwip/inet.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <lwip/sys.h>

#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"

typedef struct EebusSocketLwip {
  /** Implements the EebusSocket Interface */
  EebusSocketObject obj;

  int fd; /**< The descriptor, -1 once it is closed */
} EebusSocketLwip;

#define EEBUS_SOCKET_LWIP(obj) ((EebusSocketLwip*)(obj))

/**
 * @brief The function that gives the errno that lwIP set for the last failed socket call of the calling thread.
 *
 * It reads the errno of the C library by default, which is what lwIP sets with LWIP_ERRNO_STDINCLUDE. A port that
 * keeps it elsewhere, e.g. in a thread local storage slot, overrides it with the name of a function without
 * parameters that returns it, e.g. -DEEBUS_SOCKET_LWIP_GET_ERRNO=sys_arch_errno.
 */
#ifndef EEBUS_SOCKET_LWIP_GET_ERRNO
static int GetLibcErrno(void) {
  return errno;
}

#define EEBUS_SOCKET_LWIP_GET_ERRNO GetLibcErrno
#endif

static const int kListenBacklog = EEBUS_NATIVE_LISTEN_BACKLOG;

// The longest time between two polls of the abort callback while connecting
static const uint32_t kAbortPollMs = 100;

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

static const EebusSocketInterface kEebusSocketLwipMethods = {
    .destruct            = Destruct,
    .socket_accept       = Accept,
    .socket_set_nonblock = SetNonblock,
    .socket_wait         = Wait,
    .socket_recv         = Recv,
    .socket_send         = Send,
    .socket_shutdown     = Shutdown,
    .socket_close        = Close,
};

static EebusError EebusSocketLwipConstruct(EebusSocketLwip* self, int fd);

EebusError EebusSocketLwipConstruct(EebusSocketLwip* self, int fd) {
  // Override "virtual functions table"
  EEBUS_SOCKET_INTERFACE(self) = &kEebusSocketLwipMethods;

  self->fd = fd;

  return kEebusErrorOk;
}

// Wraps the descriptor in a socket object, which owns it from now on. Returns NULL, leaving the descriptor to the
// caller, if memory allocation failed.
static EebusSocketObject* SocketCreate(int fd) {
  EebusSocketLwip* const self = (EebusSocketLwip*)EEBUS_MALLOC(sizeof(EebusSocketLwip));
  if (self == NULL) {
    return NULL;
  }

  const EebusError err = EebusSocketLwipConstruct(self, fd);
  if (err != kEebusErrorOk) {
    // Not EebusSocketDelete(): it would close the descriptor, which stays with the caller
    EEBUS_FREE(self);
    return NULL;
  }

  return EEBUS_SOCKET_OBJECT(self);
}

static int SetBlocking(int fd, bool is_blocking) {
  // lwIP accepts nothing but O_NONBLOCK in the flags
  return lwip_fcntl(fd, F_SETFL, is_blocking ? 0 : O_NONBLOCK);
}

// Waits until the socket is readable if is_read_wanted, or writable if is_write_wanted, or until the timeout
static int WaitFd(int fd, bool is_read_wanted, bool is_write_wanted, uint32_t timeout_us) {
  if (!is_read_wanted && !is_write_wanted) {
    return kEebusSocketErrorFailed;
  }

  // FD_SET() silently ignores a descriptor that the set cannot hold
  if ((fd < LWIP_SOCKET_OFFSET) || (fd >= LWIP_SELECT_MAXNFDS)) {
    return kEebusSocketErrorFailed;
  }

  fd_set read_set;
  fd_set write_set;
  fd_set* read_fds  = NULL;
  fd_set* write_fds = NULL;

  if (is_read_wanted) {
    FD_ZERO(&read_set);
    FD_SET(fd, &read_set);
    read_fds = &read_set;
  }

  if (is_write_wanted) {
    FD_ZERO(&write_set);
    FD_SET(fd, &write_set);
    write_fds = &write_set;
  }

  struct timeval timeout = {
      .tv_sec  = (long)(timeout_us / kUsPerS),
      .tv_usec = (long)(timeout_us % kUsPerS),
  };

  const int ready = lwip_select(fd + 1, read_fds, write_fds, NULL, &timeout);
  if (ready < 0) {
    return kEebusSocketErrorFailed;
  }

  return (ready > 0) ? 1 : 0;
}

// Resolves a host name or a dotted-decimal address. A ".local" name needs LWIP_DNS_SUPPORT_MDNS_QUERIES.
static int ResolveIpv4(const char* host, uint16_t port, struct sockaddr_in* addr) {
  const struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM};

  struct addrinfo* result = NULL;
  if ((lwip_getaddrinfo(host, NULL, &hints, &result) != 0) || (result == NULL)) {
    return kEebusSocketErrorFailed;
  }

  int err = kEebusSocketErrorFailed;
  if ((result->ai_family == AF_INET) && (result->ai_addrlen >= sizeof(*addr))) {
    memcpy(addr, result->ai_addr, sizeof(*addr));
    addr->sin_port = lwip_htons(port);
    err            = 0;
  }

  lwip_freeaddrinfo(result);
  return err;
}

static int WaitConnected(int fd, uint32_t timeout_ms, int (*abort_cb)(void*), void* abort_ctx) {
  const uint32_t start = sys_now();

  for (;;) {
    if ((abort_cb != NULL) && (abort_cb(abort_ctx) != 0)) {
      return kEebusSocketErrorFailed;
    }

    const uint32_t elapsed = sys_now() - start;
    if (elapsed >= timeout_ms) {
      return kEebusSocketErrorFailed;
    }

    const uint32_t left_ms = timeout_ms - elapsed;
    const uint32_t wait_us = ((left_ms < kAbortPollMs) ? left_ms : kAbortPollMs) * kUsPerMs;

    const int ready = WaitFd(fd, false, true, wait_us);
    if (ready < 0) {
      return ready;
    }

    if (ready > 0) {
      // The socket becomes writable when the handshake ended, whether it succeeded or not
      int socket_err    = 0;
      socklen_t err_len = sizeof(socket_err);
      if ((lwip_getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_err, &err_len) != 0) || (socket_err != 0)) {
        return kEebusSocketErrorFailed;
      }

      return 0;
    }
  }
}

static int ConnectWithTimeout(
    int fd,
    const struct sockaddr_in* addr,
    uint32_t timeout_ms,
    int (*abort_cb)(void*),
    void* abort_ctx
) {
  if (SetBlocking(fd, false) != 0) {
    return kEebusSocketErrorFailed;
  }

  if (lwip_connect(fd, (const struct sockaddr*)addr, sizeof(*addr)) != 0) {
    if (EEBUS_SOCKET_LWIP_GET_ERRNO() != EINPROGRESS) {
      return kEebusSocketErrorFailed;
    }

    const int err = WaitConnected(fd, timeout_ms, abort_cb, abort_ctx);
    if (err != 0) {
      return err;
    }
  }

  return (SetBlocking(fd, true) == 0) ? 0 : kEebusSocketErrorFailed;
}

EebusSocketObject* EebusSocketCreateConnection(
    const char* host,
    uint16_t port,
    uint32_t timeout_ms,
    int (*abort_cb)(void*),
    void* abort_ctx
) {
  if (host == NULL) {
    return NULL;
  }

  struct sockaddr_in addr;
  if (ResolveIpv4(host, port, &addr) != 0) {
    return NULL;
  }

  const int fd = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) {
    return NULL;
  }

  if (ConnectWithTimeout(fd, &addr, timeout_ms, abort_cb, abort_ctx) != 0) {
    (void)lwip_close(fd);
    return NULL;
  }

  EebusSocketObject* const socket_obj = SocketCreate(fd);
  if (socket_obj == NULL) {
    (void)lwip_close(fd);
  }

  return socket_obj;
}

EebusSocketObject* EebusSocketCreateListener(uint16_t port) {
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family      = AF_INET;
  addr.sin_port        = lwip_htons(port);
  addr.sin_addr.s_addr = lwip_htonl(INADDR_ANY);

  const int fd = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) {
    return NULL;
  }

  // The server can restart while connections of its previous run are still in TIME_WAIT. It needs SO_REUSE in
  // lwipopts.h, a stack without it fails here.
  const int enable = 1;
  if ((lwip_setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable)) != 0)
      || (lwip_bind(fd, (const struct sockaddr*)&addr, sizeof(addr)) != 0) || (lwip_listen(fd, kListenBacklog) != 0)) {
    (void)lwip_close(fd);
    return NULL;
  }

  EebusSocketObject* const socket_obj = SocketCreate(fd);
  if (socket_obj == NULL) {
    (void)lwip_close(fd);
  }

  return socket_obj;
}

static void Destruct(EebusSocketObject* self) {
  Close(self);
}

static int Accept(EebusSocketObject* self, EebusSocketObject** client) {
  // Read once: Close() may reset it from another thread while this one is blocked in lwip_accept()
  const int listen_fd = EEBUS_SOCKET_LWIP(self)->fd;
  if ((listen_fd < 0) || (client == NULL)) {
    return kEebusSocketErrorFailed;
  }

  const int fd = lwip_accept(listen_fd, NULL, NULL);
  if (fd < 0) {
    // A call that was interrupted, or a connection that died before it was accepted: the caller asks again
    const int err = EEBUS_SOCKET_LWIP_GET_ERRNO();

    const bool is_transient = (err == EINTR) || (err == EAGAIN) || (err == ECONNABORTED) || (err == EPROTO);
    return is_transient ? kEebusSocketErrorTryAgain : kEebusSocketErrorFailed;
  }

  *client = SocketCreate(fd);
  if (*client == NULL) {
    (void)lwip_close(fd);
    return kEebusSocketErrorFailed;
  }

  return 0;
}

static int SetNonblock(EebusSocketObject* self) {
  const int fd = EEBUS_SOCKET_LWIP(self)->fd;
  if (fd < 0) {
    return kEebusSocketErrorFailed;
  }

  return (SetBlocking(fd, false) == 0) ? 0 : kEebusSocketErrorFailed;
}

static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us) {
  // The socket is always waited on for incoming data, and for room to write only if the caller has data to write
  return WaitFd(EEBUS_SOCKET_LWIP(self)->fd, true, wait_write, timeout_us);
}

// Maps the errno of a failed read or write to a EebusSocketError
static int ToSocketError(int err) {
  if ((err == EAGAIN) || (err == EWOULDBLOCK) || (err == EINTR)) {
    return kEebusSocketErrorTryAgain;
  }

  if ((err == ECONNRESET) || (err == EPIPE)) {
    return kEebusSocketErrorConnReset;
  }

  return kEebusSocketErrorFailed;
}

static int Recv(EebusSocketObject* self, uint8_t* buf, size_t len) {
  const int fd = EEBUS_SOCKET_LWIP(self)->fd;
  if (fd < 0) {
    return kEebusSocketErrorFailed;
  }

  const int received = (int)lwip_recv(fd, buf, len, 0);
  return (received >= 0) ? received : ToSocketError(EEBUS_SOCKET_LWIP_GET_ERRNO());
}

static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len) {
  const int fd = EEBUS_SOCKET_LWIP(self)->fd;
  if (fd < 0) {
    return kEebusSocketErrorFailed;
  }

  const int sent = (int)lwip_send(fd, buf, len, 0);
  return (sent >= 0) ? sent : ToSocketError(EEBUS_SOCKET_LWIP_GET_ERRNO());
}

static void Shutdown(EebusSocketObject* self) {
  const int fd = EEBUS_SOCKET_LWIP(self)->fd;
  if (fd >= 0) {
    // A socket that is not connected (any more) reports an error, but it has nothing left to wake up
    (void)lwip_shutdown(fd, SHUT_RDWR);
  }
}

static void Close(EebusSocketObject* self) {
  EebusSocketLwip* const lwip_socket_obj = EEBUS_SOCKET_LWIP(self);

  const int fd = lwip_socket_obj->fd;
  if (fd >= 0) {
    // The descriptor is gone whether or not lwIP reports an error, so there is nothing to do about a failure
    (void)lwip_close(fd);
    lwip_socket_obj->fd = -1;
  }
}
