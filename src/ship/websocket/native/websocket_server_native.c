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
 * @brief Server role of the native Websocket, see websocket_server_native.h
 */

#include "src/ship/websocket/native/websocket_server_native.h"

#include <string.h>

#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/common/eebus_timer/eebus_timer.h"
#include "src/common/string_util.h"
#include "src/ship/websocket/native/http_server_native.h"
#include "src/ship/websocket/native/websocket_native.h"
#include "src/ship/websocket/native/websocket_native_config.h"
#include "src/ship/websocket/native/websocket_server_creator_native.h"
#include "src/ship/websocket/websocket.h"
#include "src/ship/websocket/websocket_creator.h"

typedef struct WebsocketServerNative WebsocketServerNative;

/**
 * Server role "class": an inbound TLS+TCP Websocket connection
 */
struct WebsocketServerNative {
  /** Inherits the Websocket Native class */
  WebsocketNative obj;

  HttpServerObject* http_srv; /**< Owning server, not owned by the connection */

  const TlsCertificateObject* tls_cert; /**< Server certificate, not owned */
  WebsocketServerCallbackType conn_establish_cb;
  void* conn_establish_ctx;

  volatile bool is_attached;  /**< The SHIP layer took the connection, see WebsocketServerNativeAttach() */
  volatile bool is_abandoned; /**< The thread ended without a hand-over: the server must delete the connection */

  EebusTimerObject* handshake_timer; /**< Ends the handshake if it takes too long, deleted with the connection */

  volatile bool has_peer; /**< peer_ski and peer_fingerprint are set, the other connections may read them */
  bool is_established;    /**< kWebsocketServerEventEstablished was reported */
};

#define WEBSOCKET_SERVER_NATIVE(obj) ((WebsocketServerNative*)(obj))

/** The close code of a handshake that took too long (policy violation, RFC 6455). No frame carries it, see
 * GetCloseError() */
static const int32_t kHandshakeTimeoutCloseCode = 1008;

static void Destruct(WebsocketObject* self);

/** The server role needs no more than the shared WebsocketNative implementation, apart from its destructor */
static const WebsocketInterface kWebsocketServerNativeMethods = {
    .destruct        = Destruct,
    .write           = WebsocketNativeWrite,
    .close           = WebsocketNativeClose,
    .is_closed       = WebsocketNativeIsClosed,
    .get_close_error = WebsocketNativeGetCloseError,
    .schedule_write  = WebsocketNativeScheduleWrite,
};

static EebusError WebsocketServerNativeConstruct(
    WebsocketServerNative* self,
    HttpServerObject* http_srv,
    EebusSocketObject* client_socket,
    const TlsCertificateObject* tls_cert,
    WebsocketServerCallbackType cb,
    void* ctx
) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  const EebusError ret = WebsocketNativeConstruct(ws, true, NULL, NULL);

  // Override "virtual functions table"
  WEBSOCKET_INTERFACE(self) = &kWebsocketServerNativeMethods;

  self->http_srv           = http_srv;
  self->tls_cert           = tls_cert;
  self->conn_establish_cb  = cb;
  self->conn_establish_ctx = ctx;
  self->is_attached        = false;
  self->is_abandoned       = false;
  self->handshake_timer    = NULL;
  self->has_peer           = false;
  self->is_established     = false;

  if (ret != kEebusErrorOk) {
    return ret;
  }

  // The callback reports every handshake event, so the connection is useless without it
  if (cb == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  // The server role has no more members that need dynamic memory, the connection takes over the socket last
  WebsocketNativeSetSocket(ws, client_socket);
  return kEebusErrorOk;
}

WebsocketServerNativeObject* WebsocketServerNativeCreate(
    HttpServerObject* http_srv,
    EebusSocketObject* client_socket,
    const TlsCertificateObject* tls_cert,
    WebsocketServerCallbackType cb,
    void* ctx
) {
  WebsocketServerNative* const self = (WebsocketServerNative*)EEBUS_MALLOC(sizeof(WebsocketServerNative));
  if (self == NULL) {
    return NULL;
  }

  if (WebsocketServerNativeConstruct(self, http_srv, client_socket, tls_cert, cb, ctx) != kEebusErrorOk) {
    WebsocketDelete(WEBSOCKET_OBJECT(self));
    return NULL;
  }

  return WEBSOCKET_SERVER_NATIVE_OBJECT(self);
}

static void Destruct(WebsocketObject* self) {
  WebsocketServerNative* const ws = WEBSOCKET_SERVER_NATIVE(self);

  // Unbind first: the server only touches the connections in its list, so none of them is half destructed
  HttpServerNativeUnbind(ws->http_srv, WEBSOCKET_SERVER_NATIVE_OBJECT(ws));

  WebsocketNativeDestruct(self);

  // The thread is joined: no timeout can run from now on, so nothing uses the timer. Its deletion is left to the end
  // for a timer implementation that does not wait for a timeout that has just fired
  EebusTimerDelete(ws->handshake_timer);
  ws->handshake_timer = NULL;
}

static int OnPeer(const char* ski, const char* fingerprint, void* ctx) {
  WebsocketServerNative* const self = (WebsocketServerNative*)ctx;

  WebsocketNativeStorePeerIdentity(WEBSOCKET_NATIVE(self), ski, fingerprint);

  self->has_peer = true;

  // A non-zero result refuses the peer and aborts the handshake
  const char* const peer_ski = WebsocketNativeGetPeerSki(WEBSOCKET_NATIVE(self));
  return self->conn_establish_cb(kWebsocketServerEventHandshakeStarted, peer_ski, NULL, self->conn_establish_ctx);
}

static int ServerSendUpgradeResponse(WebsocketNative* ws, const char* accept_key) {
  const char* const response = StringFmtSprintf(
      "HTTP/1.1 101 Switching Protocols\r\n"
      "Upgrade: websocket\r\n"
      "Connection: Upgrade\r\n"
      "Sec-WebSocket-Accept: %s\r\n"
      "Sec-WebSocket-Protocol: " NATIVE_WS_SHIP_SUBPROTOCOL
      "\r\n"
      "\r\n",
      accept_key
  );

  if (response == NULL) {
    return -1;
  }

  const int ret = WebsocketNativeWriteExact(ws, (const uint8_t*)response, strlen(response));
  StringDelete((char*)response);

  return ret;
}

// Tells whether line is the request line of a Websocket upgrade, "GET <path> HTTP/1.1" (RFC 6455, section 4.2.1).
// The path is not validated, SHIP only cares about the headers.
static bool IsUpgradeRequestLine(const char* line) {
  if (strncmp(line, "GET ", 4) != 0) {
    return false;
  }

  // The last space comes before the version. If it is the one after the method, there is no path between them
  const char* const version = strrchr(line, ' ');
  if ((version == NULL) || (version <= line + 3)) {
    return false;
  }

  return strcmp(version + 1, "HTTP/1.1") == 0;
}

// Reads the upgrade request into line, which is used as the buffer of one header line, and copies the Websocket key
// into ws_key. The request has to be a Websocket upgrade of version 13 that asks for the SHIP subprotocol, as the
// response always names it (RFC 6455, section 4.2.1). A header can come in several lines, which adds up.
static int
ServerReadUpgradeRequest(WebsocketNative* ws, char* line, size_t line_size, char* ws_key, size_t ws_key_size) {
  if ((WebsocketNativeReadHeaderLine(ws, line, line_size) <= 0) || !IsUpgradeRequestLine(line)) {
    return -1;
  }

  WebsocketNativeUpgradeHeaders headers;
  if (WebsocketNativeReadUpgradeHeaders(ws, line, line_size, &headers) != 0) {
    return -1;
  }

  if (!headers.has_upgrade || !headers.has_connection || !headers.has_version || !headers.has_protocol) {
    return -1;
  }

  if (strlen(headers.key) != (ws_key_size - 1)) {
    return -1;
  }

  strncpy(ws_key, headers.key, ws_key_size - 1);

  return 0;
}

static int PerformServerHandshake(WebsocketNative* ws) {
  char ws_key[NATIVE_WS_KEY_SIZE] = {0};

  char* const line = (char*)EEBUS_MALLOC(EEBUS_NATIVE_WS_MAX_HEADER_LINE);
  if (line == NULL) {
    return -1;
  }

  const int ret = ServerReadUpgradeRequest(ws, line, EEBUS_NATIVE_WS_MAX_HEADER_LINE, ws_key, sizeof(ws_key));
  EEBUS_FREE(line);

  if (ret != 0) {
    return -1;
  }

  char accept_key[29];
  if (WebsocketNativeComputeAcceptKey(ws_key, accept_key, sizeof(accept_key)) != 0) {
    return -1;
  }

  return ServerSendUpgradeResponse(ws, accept_key);
}

// Runs when the handshake did not end in time. The timer thread only shuts the socket down: that fails the read the
// connection thread is blocked in, and the thread ends the handshake.
static void OnHandshakeTimeout(void* ctx) {
  WebsocketNativeClose(WEBSOCKET_OBJECT(ctx), kHandshakeTimeoutCloseCode, "handshake timeout");
}

// The TLS handshake, the peer SKI and the Websocket upgrade. All of them block on the socket, so a peer that stops
// sending would keep the thread for good: the timer shuts the socket down once the time for the handshake is over.
static bool RunHandshake(WebsocketServerNative* self) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  self->handshake_timer = EebusTimerCreate(OnHandshakeTimeout, self);
  if (self->handshake_timer == NULL) {
    return false;
  }

  EEBUS_TIMER_START(self->handshake_timer, EEBUS_NATIVE_HANDSHAKE_TIMEOUT_MS, false);

  bool is_done = WebsocketNativeStartTls(ws, self->tls_cert, OnPeer, self);

  // OnPeer() stores the SKI of the peer. Without it there is nothing that says who the peer is
  is_done = is_done && (WebsocketNativeGetPeerSki(ws) != NULL);

  is_done = is_done && (PerformServerHandshake(ws) == 0);

  EEBUS_TIMER_STOP(self->handshake_timer);

  // A timeout that came just before the stop has closed the connection: it is too late then, whatever the handshake did
  return is_done && !WEBSOCKET_IS_CLOSED(WEBSOCKET_OBJECT(self));
}

static bool EstablishConnection(WebsocketServerNative* self) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  if (!RunHandshake(self)) {
    return false;
  }

  // From here one thread both reads and writes on a non-blocking socket (see websocket_native.h). Activated before the
  // callback: the SHIP layer may write from within it, and a write waits for the connection to be ready
  if (WebsocketNativeActivate(ws) != 0) {
    return false;
  }

  WebsocketCreatorObject* const sc = WebsocketNativeServerCreatorCreate(WEBSOCKET_SERVER_NATIVE_OBJECT(self));
  if (sc == NULL) {
    return false;
  }

  self->is_established = true;
  const int ret = self->conn_establish_cb(kWebsocketServerEventEstablished, ws->peer_ski, sc, self->conn_establish_ctx);
  WebsocketCreatorDelete(sc);

  // Rejected by the callback, or it never called WEBSOCKET_CREATOR_CREATE_WEBSOCKET()
  return (ret == 0) && self->is_attached;
}

static void* ServerLoop(void* arg) {
  WebsocketServerNative* const self = (WebsocketServerNative*)arg;

  if (EstablishConnection(self)) {
    WebsocketNativeRecvLoop(WEBSOCKET_NATIVE(self));
    return NULL;
  }

  const char* const peer_ski = WebsocketNativeGetPeerSki(WEBSOCKET_NATIVE(self));
  if ((peer_ski != NULL) && !self->is_established) {
    self->conn_establish_cb(kWebsocketServerEventHandshakeFailed, peer_ski, NULL, self->conn_establish_ctx);
  }

  // The thread cannot delete its own connection: the destructor joins it
  self->is_abandoned = true;
  return NULL;
}

EebusError WebsocketServerNativeStart(WebsocketServerNativeObject* self) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  ws->thread = EebusThreadCreate(ServerLoop, self, EEBUS_NATIVE_WS_SERVER_STACK_SIZE, "WsServer");
  return (ws->thread != NULL) ? kEebusErrorOk : kEebusErrorThread;
}

WebsocketObject* WebsocketServerNativeAttach(WebsocketServerNativeObject* self, WebsocketCallback cb, void* ctx) {
  WebsocketServerNative* const ws_srv = WEBSOCKET_SERVER_NATIVE(self);
  WebsocketNative* const ws           = WEBSOCKET_NATIVE(self);

  ws->callback        = cb;
  ws->ctx             = ctx;
  ws_srv->is_attached = true;

  return WEBSOCKET_OBJECT(self);
}

void WebsocketServerNativeUnbindServer(WebsocketServerNativeObject* self) {
  WEBSOCKET_SERVER_NATIVE(self)->http_srv = NULL;
}

bool WebsocketServerNativeHasPeerSki(const WebsocketServerNativeObject* self, const char* ski) {
  const WebsocketServerNative* const ws_srv = (const WebsocketServerNative*)self;

  // The connection thread writes the peer before it sets the flag, and does not change it afterwards
  const char* const peer_ski = WebsocketNativeGetPeerSki(WEBSOCKET_NATIVE(ws_srv));
  return ws_srv->has_peer && (peer_ski != NULL) && StringEqualsIgnoreCase(peer_ski, ski);
}

const char* WebsocketServerNativeGetPeerFingerprint(const WebsocketServerNativeObject* self) {
  const WebsocketServerNative* const ws_srv = (const WebsocketServerNative*)self;
  return ws_srv->has_peer ? WebsocketNativeGetPeerFingerprint(WEBSOCKET_NATIVE(ws_srv)) : NULL;
}

bool WebsocketServerNativeIsAttached(const WebsocketServerNativeObject* self) {
  return WEBSOCKET_SERVER_NATIVE(self)->is_attached;
}

bool WebsocketServerNativeIsAbandoned(const WebsocketServerNativeObject* self) {
  return WEBSOCKET_SERVER_NATIVE(self)->is_abandoned;
}
