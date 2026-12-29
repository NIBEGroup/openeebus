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
 * @brief Native inbound WSS server. See websocket_native.h for the shared framing/TLS machinery this file builds on.
 *
 * Architecture
 * ------------
 *   HttpServerNative — owns the listening socket, a long-lived accept-loop thread and the collection of the
 *                    connections (WebsocketServerNative) it accepted. SHIP allows only one established WSS
 *                    connection per server instance; a second inbound attempt while one is established is closed
 *                    immediately after accept().
 *   AcceptLoop() only accept()s, does the (cheap) busy checks and creates a WebsocketServerNative, which runs the TLS
 *   server handshake, the client SKI extraction, the HTTP request parsing and the 101 response on its own thread, and
 *   then reads and writes the established connection on that same thread (see websocket_server_native.c). Up to
 *   EEBUS_NATIVE_MAX_CONCURRENT_HANDSHAKES connections can be in their handshake at once, so one slow handshake
 *   (measured ~2.3s for an RSA-2048 peer cert on the AT91SAM9261) cannot keep the accept loop from taking a concurrent
 *   inbound attempt in the meantime. See websocket_native_config.h.
 *   A connection whose thread ends without handing the connection to the SHIP layer is marked abandoned. The thread
 *   cannot delete its own connection, so AcceptLoop() and Stop() delete it (ReapAbandoned()), and Destruct()
 *   also deletes those still in their handshake. An established connection belongs to the SHIP layer, which deletes
 *   it; the destructor removes it from the collection.
 */

#include "src/ship/websocket/native/http_server_native.h"

#include <string.h>

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_mutex/eebus_mutex.h"
#include "src/common/eebus_socket/eebus_socket.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/common/vector.h"
#include "src/ship/api/http_server_interface.h"
#include "src/ship/api/tls_certificate_interface.h"
#include "src/ship/websocket/native/websocket_native_config.h"
#include "src/ship/websocket/native/websocket_server_native.h"
#include "src/ship/websocket/websocket.h"

typedef struct HttpServerNative HttpServerNative;

struct HttpServerNative {
  /** Implements the HTTP Server Interface */
  HttpServerObject obj;

  uint16_t port;
  const TlsCertificateObject* tls_cert;
  WebsocketServerCallbackType conn_establish_cb;
  void* conn_establish_ctx;

  volatile bool cancel;
  EebusSocketObject* listen_socket;  // Owned, made by Start() and deleted by Stop()
  EebusThreadObject* accept_thread;

  EebusMutexObject* mutex;  // Guards connections
  Vector connections;       // WebsocketServerNativeObject*, not owned: every accepted connection until it is destructed
};

#define HTTP_SERVER_NATIVE(obj) ((HttpServerNative*)(obj))

static void Destruct(HttpServerObject* self);
static EebusError Start(HttpServerObject* self);
static void Stop(HttpServerObject* self);
static bool GetPeerFingerprint(const HttpServerObject* self, const char* ski, char* buf, size_t buf_size);

static const HttpServerInterface kHttpServerNativeMethods = {
    .destruct             = Destruct,
    .start                = Start,
    .stop                 = Stop,
    .get_peer_fingerprint = GetPeerFingerprint,
};

static EebusError HttpServerNativeConstruct(
    HttpServerNative* self,
    uint16_t port,
    const TlsCertificateObject* tls_cert,
    WebsocketServerCallbackType conn_establish_cb,
    void* conn_establish_ctx
);
static void CountConnections(HttpServerNative* http_srv, size_t* handshakes, bool* busy);
static void ReapAbandoned(HttpServerNative* http_srv, bool handshaking);
static void AcceptBackoff(const HttpServerNative* http_srv, int32_t us);
static void StartConnection(HttpServerNative* http_srv, EebusSocketObject* client_socket);
static void* AcceptLoop(void* arg);

static EebusError HttpServerNativeConstruct(
    HttpServerNative* self,
    uint16_t port,
    const TlsCertificateObject* tls_cert,
    WebsocketServerCallbackType conn_establish_cb,
    void* conn_establish_ctx
) {
  HTTP_SERVER_INTERFACE(self) = &kHttpServerNativeMethods;

  self->port               = port;
  self->tls_cert           = tls_cert;
  self->conn_establish_cb  = conn_establish_cb;
  self->conn_establish_ctx = conn_establish_ctx;
  self->cancel             = false;
  self->listen_socket      = NULL;
  self->accept_thread      = NULL;
  self->mutex              = NULL;
  VectorConstruct(&self->connections);

  self->mutex = EebusMutexCreateRecursive();
  if (self->mutex == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  return kEebusErrorOk;
}

HttpServerObject* HttpServerCreate(
    uint16_t port,
    const TlsCertificateObject* tls_cert,
    WebsocketServerCallbackType conn_establish_cb,
    void* conn_establish_ctx
) {
  HttpServerNative* const http_srv = (HttpServerNative*)EEBUS_MALLOC(sizeof(HttpServerNative));
  if (http_srv == NULL) {
    return NULL;
  }

  if (HttpServerNativeConstruct(http_srv, port, tls_cert, conn_establish_cb, conn_establish_ctx) != kEebusErrorOk) {
    HttpServerDelete(HTTP_SERVER_OBJECT(http_srv));
    return NULL;
  }

  return HTTP_SERVER_OBJECT(http_srv);
}

static void Destruct(HttpServerObject* self) {
  HttpServerNative* const http_srv = HTTP_SERVER_NATIVE(self);

  // Without the mutex the construction failed before any connection could be added
  if (http_srv->mutex != NULL) {
    // Stop() waits only for a bounded time, so a connection may still be in its handshake
    ReapAbandoned(http_srv, true);

    // The connections of the SHIP layer outlive the server: they must not call back into it
    EEBUS_MUTEX_LOCK(http_srv->mutex);
    for (size_t i = 0; i < VectorGetSize(&http_srv->connections); ++i) {
      WebsocketServerNativeObject* const ws = (WebsocketServerNativeObject*)VectorGetElement(&http_srv->connections, i);
      WebsocketServerNativeUnbindServer(ws);
    }

    EEBUS_MUTEX_UNLOCK(http_srv->mutex);
  }

  VectorDestruct(&http_srv->connections);

  EebusMutexDelete(http_srv->mutex);
  http_srv->mutex = NULL;
}

static EebusError Start(HttpServerObject* self) {
  HttpServerNative* const http_srv = HTTP_SERVER_NATIVE(self);

  http_srv->listen_socket = EebusSocketCreateListener(http_srv->port);
  if (http_srv->listen_socket == NULL) {
    return kEebusErrorCommunication;
  }

  http_srv->accept_thread = EebusThreadCreate(AcceptLoop, http_srv, EEBUS_NATIVE_HTTP_ACCEPT_STACK_SIZE, "HttpAccept");
  if (http_srv->accept_thread == NULL) {
    EebusSocketDelete(http_srv->listen_socket);
    http_srv->listen_socket = NULL;
    return kEebusErrorThread;
  }

  return kEebusErrorOk;
}

static void Stop(HttpServerObject* self) {
  HttpServerNative* const http_srv = HTTP_SERVER_NATIVE(self);
  http_srv->cancel                 = true;

  // Closing the listening socket is the only way to unblock the accept. The socket is deleted after the join, as
  // AcceptLoop() may still use it
  if (http_srv->listen_socket != NULL) {
    EEBUS_SOCKET_CLOSE(http_srv->listen_socket);
  }

  if (http_srv->accept_thread != NULL) {
    EEBUS_THREAD_JOIN(http_srv->accept_thread);
    EebusThreadDelete(http_srv->accept_thread);
    http_srv->accept_thread = NULL;
  }

  EebusSocketDelete(http_srv->listen_socket);
  http_srv->listen_socket = NULL;

  // No connection is added from here on. Closing unblocks the handshakes and ends the established connection
  EEBUS_MUTEX_LOCK(http_srv->mutex);
  for (size_t i = 0; i < VectorGetSize(&http_srv->connections); ++i) {
    WebsocketServerNativeObject* const ws = (WebsocketServerNativeObject*)VectorGetElement(&http_srv->connections, i);
    if (!WEBSOCKET_IS_CLOSED(WEBSOCKET_OBJECT(ws))) {
      WEBSOCKET_CLOSE(WEBSOCKET_OBJECT(ws), 1001, "server stopping");
    }
  }

  EEBUS_MUTEX_UNLOCK(http_srv->mutex);

  // Best-effort wait, bounded to 3 s, for the handshakes to end; Destruct() deletes the ones that are still running
  for (int i = 0; i < 60; i++) {
    ReapAbandoned(http_srv, false);

    size_t handshakes;
    bool busy;
    CountConnections(http_srv, &handshakes, &busy);
    if (handshakes == 0) {
      break;
    }

    EebusThreadUsleep(50000);
  }
}

// Finds the connection whose peer has the SKI. The caller holds the mutex of the server, which keeps the connection in
// its collection: the connection is deleted only after it is removed from there.
static WebsocketServerNativeObject* GetWebsocketServerWithSki(HttpServerNative* http_srv, const char* ski) {
  for (size_t i = 0; i < VectorGetSize(&http_srv->connections); ++i) {
    WebsocketServerNativeObject* const ws = (WebsocketServerNativeObject*)VectorGetElement(&http_srv->connections, i);
    if (WebsocketServerNativeHasPeerSki(ws, ski)) {
      return ws;
    }
  }

  return NULL;
}

// Each connection thread calls the SHIP callback on its own, and the connections run concurrently, so the fingerprint
// is kept by the connection and found by the SKI that the callback was given: no peer gets the fingerprint of another.
// The caller gets a copy, as the connection may be deleted once the mutex is released
static bool GetPeerFingerprint(const HttpServerObject* self, const char* ski, char* buf, size_t buf_size) {
  HttpServerNative* const http_srv = HTTP_SERVER_NATIVE(self);

  // The fingerprint is copied under the mutex, which keeps the connection in the collection and so alive
  EEBUS_MUTEX_LOCK(http_srv->mutex);
  const WebsocketServerNativeObject* const ws = GetWebsocketServerWithSki(http_srv, ski);

  const char* const fingerprint = (ws != NULL) ? WebsocketServerNativeGetPeerFingerprint(ws) : NULL;

  bool is_copied = false;
  if ((fingerprint != NULL) && (strlen(fingerprint) < buf_size)) {
    strcpy(buf, fingerprint);
    is_copied = true;
  }

  EEBUS_MUTEX_UNLOCK(http_srv->mutex);

  return is_copied;
}

void HttpServerNativeUnbind(HttpServerObject* http_srv_obj, WebsocketServerNativeObject* ws) {
  if (http_srv_obj == NULL) {
    return;
  }

  HttpServerNative* const http_srv = HTTP_SERVER_NATIVE(http_srv_obj);

  EEBUS_MUTEX_LOCK(http_srv->mutex);
  VectorRemove(&http_srv->connections, ws);
  EEBUS_MUTEX_UNLOCK(http_srv->mutex);
}

static void CountConnections(HttpServerNative* http_srv, size_t* handshakes, bool* busy) {
  *handshakes = 0;
  *busy       = false;

  EEBUS_MUTEX_LOCK(http_srv->mutex);
  for (size_t i = 0; i < VectorGetSize(&http_srv->connections); ++i) {
    const WebsocketServerNativeObject* const ws
        = (const WebsocketServerNativeObject*)VectorGetElement(&http_srv->connections, i);
    if (!WebsocketServerNativeIsAttached(ws)) {
      (*handshakes)++;
    } else if (!WEBSOCKET_IS_CLOSED(WEBSOCKET_OBJECT(ws))) {
      *busy = true;
    }
  }

  EEBUS_MUTEX_UNLOCK(http_srv->mutex);
}

static void ReapAbandoned(HttpServerNative* http_srv, bool handshaking) {
  for (;;) {
    WebsocketServerNativeObject* abandoned = NULL;

    EEBUS_MUTEX_LOCK(http_srv->mutex);
    for (size_t i = 0; (i < VectorGetSize(&http_srv->connections)) && (abandoned == NULL); ++i) {
      WebsocketServerNativeObject* const ws = (WebsocketServerNativeObject*)VectorGetElement(&http_srv->connections, i);
      if (WebsocketServerNativeIsAbandoned(ws) || (handshaking && !WebsocketServerNativeIsAttached(ws))) {
        abandoned = ws;
      }
    }

    EEBUS_MUTEX_UNLOCK(http_srv->mutex);

    if (abandoned == NULL) {
      return;
    }

    // The destructor removes it from the collection
    WebsocketDelete(WEBSOCKET_OBJECT(abandoned));
  }
}

// Sleeps for @p us microseconds, or until the server is stopped
static void AcceptBackoff(const HttpServerNative* http_srv, int32_t us) {
  // The longest sleep in one piece, so that Stop() does not wait for the whole pause
  static const int32_t kAcceptBackoffSliceUs = 100000;

  for (int32_t slept = 0; (slept < us) && !http_srv->cancel; slept += kAcceptBackoffSliceUs) {
    EebusThreadUsleep(kAcceptBackoffSliceUs);
  }
}

// Creates the connection for an accepted socket, adds it to the collection and starts its thread. Takes over
// client_socket: it is deleted here if there is no connection, or by the connection
static void StartConnection(HttpServerNative* http_srv, EebusSocketObject* client_socket) {
  WebsocketServerNativeObject* const ws = WebsocketServerNativeCreate(
      HTTP_SERVER_OBJECT(http_srv),
      client_socket,
      http_srv->tls_cert,
      http_srv->conn_establish_cb,
      http_srv->conn_establish_ctx
  );

  if (ws == NULL) {
    EebusSocketDelete(client_socket);
    return;
  }

  EEBUS_MUTEX_LOCK(http_srv->mutex);
  VectorPushBack(&http_srv->connections, ws);
  EEBUS_MUTEX_UNLOCK(http_srv->mutex);

  if (WebsocketServerNativeStart(ws) != kEebusErrorOk) {
    // No thread was started, and the destructor removes the connection from the collection
    WebsocketDelete(WEBSOCKET_OBJECT(ws));
  }
}

static void* AcceptLoop(void* arg) {
  HttpServerNative* const http_srv = (HttpServerNative*)arg;

  // The pause after a failed accept: it starts at the minimum and doubles with every failure in a row, up to the
  // maximum
  static const int32_t kAcceptBackoffMinUs = 100000;
  static const int32_t kAcceptBackoffMaxUs = 1000000;

  int32_t backoff_us = kAcceptBackoffMinUs;
  while (!http_srv->cancel) {
    EebusSocketObject* client_socket = NULL;
    const int accept_err             = EEBUS_SOCKET_ACCEPT(http_srv->listen_socket, &client_socket);
    if (accept_err != 0) {
      if (http_srv->cancel) {
        break;
      }

      // The socket waited for a bounded time and no connection came, or the call was interrupted or the connection was
      // aborted before it was accepted: the listening socket works, ask again
      if (accept_err == kEebusSocketErrorTryAgain) {
        backoff_us = kAcceptBackoffMinUs;
        continue;
      }

      // Persistent failures (link down, no free PCB) would otherwise spin here and starve the idle task: pause, for
      // longer with every failure in a row
      AcceptBackoff(http_srv, backoff_us);
      backoff_us = (backoff_us > kAcceptBackoffMaxUs / 2) ? kAcceptBackoffMaxUs : (backoff_us * 2);
      continue;
    }

    backoff_us = kAcceptBackoffMinUs;

    ReapAbandoned(http_srv, false);

    size_t handshakes;
    bool busy;
    CountConnections(http_srv, &handshakes, &busy);

    // There is no queue: the cap on concurrent handshakes bounds memory and stack use, it is not an admission
    // control policy
    if (busy || (handshakes >= EEBUS_NATIVE_MAX_CONCURRENT_HANDSHAKES) || http_srv->cancel) {
      EebusSocketDelete(client_socket);
      continue;
    }

    StartConnection(http_srv, client_socket);
  }

  return NULL;
}
