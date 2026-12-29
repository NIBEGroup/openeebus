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
 * @brief The sockets of the native Websocket backend on POSIX sockets (Linux, macOS)
 *
 * IPv4 only, like the lwIP sockets. SIGPIPE is not raised by a write to a closed connection: the sockets have
 * SO_NOSIGPIPE, or the writes MSG_NOSIGNAL where the platform has it instead.
 */

#include "src/common/eebus_socket/eebus_socket.h"
#include "src/ship/websocket/native/websocket_native_config.h"

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"

typedef struct EebusSocketPosix {
  /** Implements the EebusSocket Interface */
  EebusSocketObject obj;

  int fd; /**< The descriptor, -1 once it is closed */
} EebusSocketPosix;

#define EEBUS_SOCKET_POSIX(obj) ((EebusSocketPosix*)(obj))

static const int kListenBacklog = EEBUS_NATIVE_LISTEN_BACKLOG;

// The longest time between two polls of the abort callback while connecting
static const uint32_t kAbortPollMs = 100;

// The longest time that Accept() waits for a connection before it returns, so that the caller can stop it. On POSIX
// the close of a listening socket does not wake a thread that waits in accept()
static const uint32_t kAcceptPollMs = 100;

static const uint32_t kMsPerS  = 1000;
static const uint32_t kUsPerMs = 1000;
static const uint32_t kNsPerMs = 1000000;

// A write to a connection that the peer closed must give an error, not raise SIGPIPE
#ifdef MSG_NOSIGNAL
#define EEBUS_SOCKET_POSIX_SEND_FLAGS MSG_NOSIGNAL
#else
#define EEBUS_SOCKET_POSIX_SEND_FLAGS 0
#endif

static void Destruct(EebusSocketObject* self);
static int Accept(EebusSocketObject* self, EebusSocketObject** client);
static int SetNonblock(EebusSocketObject* self);
static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us);
static int Recv(EebusSocketObject* self, uint8_t* buf, size_t len);
static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len);
static void Shutdown(EebusSocketObject* self);
static void Close(EebusSocketObject* self);

static const EebusSocketInterface kEebusSocketPosixMethods = {
    .destruct            = Destruct,
    .socket_accept       = Accept,
    .socket_set_nonblock = SetNonblock,
    .socket_wait         = Wait,
    .socket_recv         = Recv,
    .socket_send         = Send,
    .socket_shutdown     = Shutdown,
    .socket_close        = Close,
};

static EebusError EebusSocketPosixConstruct(EebusSocketPosix* self, int fd);

EebusError EebusSocketPosixConstruct(EebusSocketPosix* self, int fd) {
  // Override "virtual functions table"
  EEBUS_SOCKET_INTERFACE(self) = &kEebusSocketPosixMethods;

  self->fd = fd;

  return kEebusErrorOk;
}

// Wraps the descriptor in a socket object, which owns it from now on. Returns NULL, leaving the descriptor to the
// caller, if memory allocation failed.
static EebusSocketObject* SocketCreate(int fd) {
  EebusSocketPosix* const self = (EebusSocketPosix*)EEBUS_MALLOC(sizeof(EebusSocketPosix));
  if (self == NULL) {
    return NULL;
  }

  const EebusError err = EebusSocketPosixConstruct(self, fd);
  if (err != kEebusErrorOk) {
    // Not EebusSocketDelete(): it would close the descriptor, which stays with the caller
    EEBUS_FREE(self);
    return NULL;
  }

  return EEBUS_SOCKET_OBJECT(self);
}

static int SetBlocking(int fd, bool is_blocking) {
  const int flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0) {
    return -1;
  }

  const int new_flags = is_blocking ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK);
  return (new_flags == flags) ? 0 : fcntl(fd, F_SETFL, new_flags);
}

// A write to a connection that the peer closed gives an error instead of SIGPIPE, where the platform has the option
static void DisableSigpipe(int fd) {
#ifdef SO_NOSIGPIPE
  const int enable = 1;
  (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enable, sizeof(enable));
#else
  UNUSED(fd);
#endif
}

// Wraps after about 49 days, so callers only use the difference of two readings
static uint32_t NowMs(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);

  return (uint32_t)ts.tv_sec * kMsPerS + (uint32_t)ts.tv_nsec / kNsPerMs;
}

// Waits until the socket is readable if is_read_wanted, or writable if is_write_wanted, or until the timeout.
// A signal that interrupts the wait counts as a timeout: the callers poll again.
static int WaitFd(int fd, bool is_read_wanted, bool is_write_wanted, uint32_t timeout_us) {
  struct pollfd pfd = {.fd = fd, .events = 0, .revents = 0};
  if (is_read_wanted) {
    pfd.events |= POLLIN;
  }

  if (is_write_wanted) {
    pfd.events |= POLLOUT;
  }

  const int timeout_ms = (int)((timeout_us + kUsPerMs - 1) / kUsPerMs);

  const int ready = poll(&pfd, 1, timeout_ms);
  if (ready < 0) {
    return (errno == EINTR) ? 0 : kEebusSocketErrorFailed;
  }

  return (ready > 0) ? 1 : 0;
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
  if ((result->ai_family == AF_INET) && (result->ai_addrlen >= sizeof(*addr))) {
    memcpy(addr, result->ai_addr, sizeof(*addr));
    addr->sin_port = htons(port);
    err            = 0;
  }

  freeaddrinfo(result);
  return err;
}

static int WaitConnected(int fd, uint32_t timeout_ms, int (*abort_cb)(void*), void* abort_ctx) {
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

    const int ready = WaitFd(fd, false, true, wait_us);
    if (ready < 0) {
      return ready;
    }

    if (ready > 0) {
      // The socket becomes writable when the handshake ended, whether it succeeded or not
      int socket_err    = 0;
      socklen_t err_len = sizeof(socket_err);
      if ((getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_err, &err_len) != 0) || (socket_err != 0)) {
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

  if (connect(fd, (const struct sockaddr*)addr, sizeof(*addr)) != 0) {
    if ((errno != EINPROGRESS) && (errno != EINTR)) {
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

  const int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) {
    return NULL;
  }

  DisableSigpipe(fd);

  if (ConnectWithTimeout(fd, &addr, timeout_ms, abort_cb, abort_ctx) != 0) {
    (void)close(fd);
    return NULL;
  }

  EebusSocketObject* const socket_obj = SocketCreate(fd);
  if (socket_obj == NULL) {
    (void)close(fd);
  }

  return socket_obj;
}

EebusSocketObject* EebusSocketCreateListener(uint16_t port) {
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family      = AF_INET;
  addr.sin_port        = htons(port);
  addr.sin_addr.s_addr = htonl(INADDR_ANY);

  const int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) {
    return NULL;
  }

  // The server can restart while connections of its previous run are still in TIME_WAIT
  const int enable = 1;
  if ((setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable)) != 0)
      || (bind(fd, (const struct sockaddr*)&addr, sizeof(addr)) != 0) || (listen(fd, kListenBacklog) != 0)) {
    (void)close(fd);
    return NULL;
  }

  EebusSocketObject* const socket_obj = SocketCreate(fd);
  if (socket_obj == NULL) {
    (void)close(fd);
  }

  return socket_obj;
}

static void Destruct(EebusSocketObject* self) {
  Close(self);
}

static int Accept(EebusSocketObject* self, EebusSocketObject** client) {
  // Read once: Close() may reset it from another thread while this one is waiting
  const int listen_fd = EEBUS_SOCKET_POSIX(self)->fd;
  if ((listen_fd < 0) || (client == NULL)) {
    return kEebusSocketErrorFailed;
  }

  // Closing the listening socket does not wake a thread in accept(), so the wait is bounded and the caller asks again
  const int ready = WaitFd(listen_fd, true, false, kAcceptPollMs * kUsPerMs);
  if (ready < 0) {
    return kEebusSocketErrorFailed;
  }

  if (ready == 0) {
    return kEebusSocketErrorTryAgain;
  }

  const int fd = accept(listen_fd, NULL, NULL);
  if (fd < 0) {
    // No connection to take now, or one that died before it was accepted: the caller asks again
    const int err = errno;

    const bool is_transient = (err == EINTR) || (err == EAGAIN) || (err == ECONNABORTED) || (err == EPROTO);
    return is_transient ? kEebusSocketErrorTryAgain : kEebusSocketErrorFailed;
  }

  DisableSigpipe(fd);

  // The accepted socket is blocking, as the interface says, whatever the listening socket gave it
  if (SetBlocking(fd, true) != 0) {
    (void)close(fd);
    return kEebusSocketErrorFailed;
  }

  *client = SocketCreate(fd);
  if (*client == NULL) {
    (void)close(fd);
    return kEebusSocketErrorFailed;
  }

  return 0;
}

static int SetNonblock(EebusSocketObject* self) {
  const int fd = EEBUS_SOCKET_POSIX(self)->fd;
  if (fd < 0) {
    return kEebusSocketErrorFailed;
  }

  return (SetBlocking(fd, false) == 0) ? 0 : kEebusSocketErrorFailed;
}

static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us) {
  const int fd = EEBUS_SOCKET_POSIX(self)->fd;
  if (fd < 0) {
    return kEebusSocketErrorFailed;
  }

  // The socket is always waited on for incoming data, and for room to write only if the caller has data to write
  return WaitFd(fd, true, wait_write, timeout_us);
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
  const int fd = EEBUS_SOCKET_POSIX(self)->fd;
  if (fd < 0) {
    return kEebusSocketErrorFailed;
  }

  const ssize_t received = recv(fd, buf, len, 0);
  return (received >= 0) ? (int)received : ToSocketError(errno);
}

static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len) {
  const int fd = EEBUS_SOCKET_POSIX(self)->fd;
  if (fd < 0) {
    return kEebusSocketErrorFailed;
  }

  const ssize_t sent = send(fd, buf, len, EEBUS_SOCKET_POSIX_SEND_FLAGS);
  return (sent >= 0) ? (int)sent : ToSocketError(errno);
}

static void Shutdown(EebusSocketObject* self) {
  const int fd = EEBUS_SOCKET_POSIX(self)->fd;
  if (fd >= 0) {
    // A socket that is not connected (any more) reports an error, but it has nothing left to wake up
    (void)shutdown(fd, SHUT_RDWR);
  }
}

static void Close(EebusSocketObject* self) {
  EebusSocketPosix* const posix_socket = EEBUS_SOCKET_POSIX(self);

  const int fd = posix_socket->fd;
  if (fd >= 0) {
    // The descriptor is gone whether or not close() reports an error, so there is nothing to do about a failure
    (void)close(fd);
    posix_socket->fd = -1;
  }
}
