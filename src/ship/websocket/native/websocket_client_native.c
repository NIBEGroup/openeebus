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
 * @brief Native outbound Websocket (WSS) client. See websocket_native.h for the shared framing/TLS machinery this file
 *        builds on.
 *
 * Threading model
 * ---------------
 *   One background thread per connection: connects, performs the TLS +
 *   HTTP/Websocket upgrade handshake (blocking), then switches the socket to
 *   non-blocking and runs WebsocketNativeRecvLoop() for the connection's
 *   lifetime. That same thread also sends everything Write()/Close() queue
 *   (see websocket_native.h); there is no separate writer thread.
 */

#include "src/ship/websocket/native/websocket_client_native.h"

#include <stdlib.h>
#include <string.h>

#include "src/common/eebus_malloc.h"
#include "src/common/eebus_socket/eebus_socket.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/common/string_util.h"
#include "src/ship/websocket/native/tls/tls_peer.h"
#include "src/ship/websocket/native/websocket_native.h"
#include "src/ship/websocket/native/websocket_native_config.h"
#include "src/ship/websocket/websocket.h"

typedef struct WebsocketClientNative WebsocketClientNative;

struct WebsocketClientNative {
  /** Inherits the Websocket Native class */
  WebsocketNative obj;

  char* uri;
  char* address;             // Address to connect to, NULL for the host of the URI
  char* remote_ski;          // Expected SKI, NULL or empty if not given
  char* remote_fingerprint;  // Expected certificate fingerprint, NULL or empty if not given
  const TlsCertificateObject* tls_cert;
  bool is_peer_trusted;  // The peer SKI of the TLS handshake is the expected one
};

#define WEBSOCKET_CLIENT_NATIVE(obj) ((WebsocketClientNative*)(obj))

static void Destruct(WebsocketObject* self);

static const WebsocketInterface kNativeClientMethods = {
    .destruct        = Destruct,
    .write           = WebsocketNativeWrite,
    .close           = WebsocketNativeClose,
    .is_closed       = WebsocketNativeIsClosed,
    .get_close_error = WebsocketNativeGetCloseError,
    .schedule_write  = WebsocketNativeScheduleWrite,
};

static int ParseWssUri(char* uri, const char** host_out, uint16_t* port_out, const char** path_out);
static int ClientSendUpgradeRequest(
    WebsocketClientNative* self,
    const char* host,
    uint16_t port,
    const char* path,
    const char* ws_key
);
static int ReadUpgradeResponse(WebsocketClientNative* self, const char* expected_accept, char* line, size_t line_size);
static int PerformHandshake(WebsocketClientNative* self, const char* host, uint16_t port, const char* path);
static int ClientConnectAborted(void* ctx);
static int OnPeer(const char* ski, const char* fingerprint, void* ctx);
static bool EstablishConnection(WebsocketClientNative* self);
static void CloseConnection(WebsocketNative* ws);
static void* ClientLoop(void* arg);
static EebusError WebsocketNativeClientConstruct(
    WebsocketClientNative* self,
    const char* uri,
    const char* address,
    const TlsCertificateObject* tls_cert,
    const char* remote_ski,
    const char* remote_fingerprint,
    WebsocketCallback cb,
    void* ctx
);
static EebusError WebsocketNativeClientTryStart(WebsocketClientNative* self);

static EebusError WebsocketNativeClientConstruct(
    WebsocketClientNative* self,
    const char* uri,
    const char* address,
    const TlsCertificateObject* tls_cert,
    const char* remote_ski,
    const char* remote_fingerprint,
    WebsocketCallback cb,
    void* ctx
) {
  const EebusError ret = WebsocketNativeConstruct(WEBSOCKET_NATIVE(self), false, cb, ctx);

  // Override "virtual functions table"
  WEBSOCKET_INTERFACE(self) = &kNativeClientMethods;

  self->uri                = NULL;
  self->address            = NULL;
  self->remote_ski         = NULL;
  self->remote_fingerprint = NULL;
  self->tls_cert           = tls_cert;

  self->is_peer_trusted = false;

  if (ret != kEebusErrorOk) {
    return ret;
  }

  // The peer is known by its SKI, by its fingerprint or by both, and the client does not connect to an unknown one
  if (StringIsEmpty(remote_ski) && StringIsEmpty(remote_fingerprint)) {
    return kEebusErrorInputArgumentNull;
  }

  self->uri = StringCopy(uri);
  if (self->uri == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  // StringCopy() gives NULL for NULL, so only a copy that fails for a given value is an error
  self->address = StringCopy(address);
  if ((address != NULL) && (self->address == NULL)) {
    return kEebusErrorMemoryAllocate;
  }

  // Either one can be left out, whether the peer is known by one of them is decided in OnPeer()
  self->remote_ski = StringCopy(remote_ski);
  if ((remote_ski != NULL) && (self->remote_ski == NULL)) {
    return kEebusErrorMemoryAllocate;
  }

  self->remote_fingerprint = StringCopy(remote_fingerprint);
  if ((remote_fingerprint != NULL) && (self->remote_fingerprint == NULL)) {
    return kEebusErrorMemoryAllocate;
  }

  return kEebusErrorOk;
}

static EebusError WebsocketNativeClientTryStart(WebsocketClientNative* self) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  ws->thread = EebusThreadCreate(ClientLoop, self, EEBUS_NATIVE_WS_CLIENT_STACK_SIZE, "WsClient");
  return (ws->thread != NULL) ? kEebusErrorOk : kEebusErrorThread;
}

WebsocketObject* WebsocketNativeClientOpen(
    const char* uri,
    const char* address,
    const TlsCertificateObject* tls_cert,
    const char* remote_ski,
    const char* remote_fingerprint,
    WebsocketCallback cb,
    void* ctx
) {
  WebsocketClientNative* const self = (WebsocketClientNative*)EEBUS_MALLOC(sizeof(WebsocketClientNative));
  if (self == NULL) {
    return NULL;
  }

  if (WebsocketNativeClientConstruct(self, uri, address, tls_cert, remote_ski, remote_fingerprint, cb, ctx)
      != kEebusErrorOk) {
    WebsocketDelete(WEBSOCKET_OBJECT(self));
    return NULL;
  }

  if (WebsocketNativeClientTryStart(self) != kEebusErrorOk) {
    WebsocketDelete(WEBSOCKET_OBJECT(self));
    return NULL;
  }

  return WEBSOCKET_OBJECT(self);
}

static void Destruct(WebsocketObject* self) {
  WebsocketClientNative* const client = WEBSOCKET_CLIENT_NATIVE(self);

  WebsocketNativeDestruct(self);

  StringDelete(client->uri);
  client->uri = NULL;

  StringDelete(client->address);
  client->address = NULL;

  StringDelete(client->remote_ski);
  client->remote_ski = NULL;

  StringDelete(client->remote_fingerprint);
  client->remote_fingerprint = NULL;
}

// Splits "wss://host:port/path" in place: host_out points to the host, which is NUL-terminated inside uri, and path_out
// to the path inside uri, or to "/" if there is none. Returns 0 on success, -1 on a malformed URI. It modifies uri, so
// call it once
static int ParseWssUri(char* uri, const char** host_out, uint16_t* port_out, const char** path_out) {
  static const char kScheme[]      = "wss://";
  static const char kDefaultPath[] = "/";

  if (strncmp(uri, kScheme, sizeof(kScheme) - 1) != 0) {
    return -1;
  }

  char* const authority = uri + (sizeof(kScheme) - 1);
  char* const slash     = strchr(authority, '/');
  char* const colon     = strchr(authority, ':');

  if ((colon == NULL) || (colon == authority) || (slash != NULL && colon > slash)) {
    return -1;
  }

  // The port ends at the path, or at the end of the URI.
  // The slash of the path is NUL-terminated for the conversion and restored
  if (slash != NULL) {
    *slash = '\0';
  }

  uint16_t port = 0;

  const bool is_port_valid = StringToUint16(colon + 1, &port) && (port != 0);
  if (slash != NULL) {
    *slash = '/';
  }

  if (!is_port_valid) {
    return -1;
  }

  *port_out = port;

  *colon    = '\0';
  *host_out = authority;
  *path_out = (slash != NULL) ? slash : kDefaultPath;
  return 0;
}

// The Host header carries the port unless it is the default one of wss (RFC 6455, section 4.1, and RFC 9110, section
// 7.2), so that a server that checks the header accepts the request
static int ClientSendUpgradeRequest(
    WebsocketClientNative* self,
    const char* host,
    uint16_t port,
    const char* path,
    const char* ws_key
) {
  static const uint16_t kWssDefaultPort = 443;

  const char* const authority
      = (port != kWssDefaultPort) ? StringFmtSprintf("%s:%u", host, (unsigned)port) : StringCopy(host);
  if (authority == NULL) {
    return -1;
  }

  const char* const request = StringFmtSprintf(
      "GET %s HTTP/1.1\r\n"
      "Host: %s\r\n"
      "Upgrade: websocket\r\n"
      "Connection: Upgrade\r\n"
      "Sec-WebSocket-Key: %s\r\n"
      "Sec-WebSocket-Version: 13\r\n"
      "Sec-WebSocket-Protocol: " NATIVE_WS_SHIP_SUBPROTOCOL
      "\r\n"
      "\r\n",
      path,
      authority,
      ws_key
  );

  StringDelete((char*)authority);
  if (request == NULL) {
    return -1;
  }

  const int ret = WebsocketNativeWriteExact(WEBSOCKET_NATIVE(self), (const uint8_t*)request, strlen(request));
  StringDelete((char*)request);

  return ret;
}

// Tells whether line is the status line of a Websocket upgrade, "HTTP/1.1 101 <reason>" (RFC 6455, section 4.1). The
// reason phrase can be empty and is not checked.
static bool IsUpgradeStatusLine(const char* line) {
  static const char kStatus[] = "HTTP/1.1 101";

  const size_t len = sizeof(kStatus) - 1;
  return (strncmp(line, kStatus, len) == 0) && ((line[len] == ' ') || (line[len] == '\0'));
}

// Reads the upgrade response and checks it (RFC 6455, section 4.1): the status 101, Upgrade: websocket, Connection:
// Upgrade, the accept key that belongs to the request, and the SHIP subprotocol that the request offered. line is the
// buffer of one header line
static int ReadUpgradeResponse(WebsocketClientNative* self, const char* expected_accept, char* line, size_t line_size) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  const int n = WebsocketNativeReadHeaderLine(ws, line, line_size);
  if (n <= 0) {
    return -1;
  }

  if (!IsUpgradeStatusLine(line)) {
    return -1;
  }

  WebsocketNativeUpgradeHeaders headers;
  if (WebsocketNativeReadUpgradeHeaders(ws, line, line_size, &headers) != 0) {
    return -1;
  }

  // The server has to select the subprotocol that was offered: without it this is no SHIP transport (RFC 6455,
  // section 4.1)
  if (!headers.has_upgrade || !headers.has_connection || !headers.has_protocol) {
    return -1;
  }

  return (strcmp(headers.accept, expected_accept) == 0) ? 0 : -1;
}

static int PerformHandshake(WebsocketClientNative* self, const char* host, uint16_t port, const char* path) {
  char ws_key[25];
  if (WebsocketNativeGenerateKey(ws_key, sizeof(ws_key)) != 0) {
    return -1;
  }

  char expected_accept[29];
  if (WebsocketNativeComputeAcceptKey(ws_key, expected_accept, sizeof(expected_accept)) != 0) {
    return -1;
  }

  if (ClientSendUpgradeRequest(self, host, port, path, ws_key) != 0) {
    return -1;
  }

  char* const line = (char*)EEBUS_MALLOC(EEBUS_NATIVE_WS_MAX_HEADER_LINE);
  if (line == NULL) {
    return -1;
  }

  const int ret = ReadUpgradeResponse(self, expected_accept, line, EEBUS_NATIVE_WS_MAX_HEADER_LINE);
  EEBUS_FREE(line);

  return ret;
}

static int ClientConnectAborted(void* ctx) {
  return ((WebsocketNative*)ctx)->is_closed ? 1 : 0;
}

// Called in the middle of the TLS handshake, as soon as the certificate of the peer arrives. A non-zero result aborts
// the handshake, which then proves that the peer holds the key of that certificate
static int OnPeer(const char* ski, const char* fingerprint, void* ctx) {
  WebsocketClientNative* const self = (WebsocketClientNative*)ctx;

  self->is_peer_trusted = TlsPeerIsExpected(self->remote_ski, self->remote_fingerprint, ski, fingerprint);

  if (!self->is_peer_trusted) {
    return -1;
  }

  WebsocketNativeStorePeerIdentity(WEBSOCKET_NATIVE(self), ski, fingerprint);
  return 0;
}

// Connects, runs the TLS and upgrade handshakes and checks the peer SKI. On a failure it returns false, after it
// reported why unless the connection was closed meanwhile
static bool EstablishConnection(WebsocketClientNative* self) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  const char* host = NULL;
  uint16_t port    = 0;
  const char* path = NULL;

  if (ParseWssUri(self->uri, &host, &port, &path) != 0) {
    WebsocketNativeReportError(ws, "Malformed WSS URI");
    return false;
  }

  // Bounded and abortable, so a dead network cannot keep Destruct() waiting.
  // The socket is published only once connected, so Close() never shuts down a connecting one
  const uint32_t connect_timeout_ms = EEBUS_NATIVE_WS_CONNECT_TIMEOUT_MS;
  const char* const target          = (self->address != NULL) ? self->address : host;
  EebusSocketObject* const socket
      = EebusSocketCreateConnection(target, port, connect_timeout_ms, ClientConnectAborted, ws);
  if (socket == NULL) {
    WebsocketNativeReportError(ws, "TCP connect failed");
    return false;
  }

  EEBUS_MUTEX_LOCK(ws->wr_mutex);
  WebsocketNativeSetSocket(ws, socket);
  const bool is_closed_meanwhile = ws->is_closed;
  EEBUS_MUTEX_UNLOCK(ws->wr_mutex);

  // Close() ran while connecting and found no socket to shut down: stop, Destruct() closes it after the join
  if (is_closed_meanwhile) {
    return false;
  }

  // The peer is checked in the middle of the handshake only, which stops as soon as the peer has the wrong one
  if (!WebsocketNativeStartTls(ws, self->tls_cert, OnPeer, self)) {
    WebsocketNativeReportError(ws, "TLS handshake failed");
    return false;
  }

  // Without the SKI of the peer there is nothing that says who it is
  if (!self->is_peer_trusted) {
    WebsocketNativeReportError(ws, "Peer is not the expected one");
    return false;
  }

  if (PerformHandshake(self, host, port, path) != 0) {
    WebsocketNativeReportError(ws, "Websocket upgrade handshake failed");
    return false;
  }

  // Connection fully established. From here this thread both reads and (via ws->wr_queue, see websocket_native.h)
  // writes on a non-blocking socket
  if (WebsocketNativeActivate(ws) != 0) {
    WebsocketNativeReportError(ws, "Failed to enter non-blocking I/O mode");
    return false;
  }

  return true;
}

// Ends a connection that never got to its I/O loop: closes its socket and reports the close
static void CloseConnection(WebsocketNative* ws) {
  EEBUS_MUTEX_LOCK(ws->wr_mutex);
  if (!ws->is_closed) {
    ws->is_closed = true;
    WebsocketNativeCloseSocket(ws);
  }

  EEBUS_MUTEX_UNLOCK(ws->wr_mutex);
  WebsocketNativeFireCallback(ws, kWebsocketCallbackTypeClose, NULL, 0);
}

static void* ClientLoop(void* arg) {
  WebsocketClientNative* const self = (WebsocketClientNative*)arg;

  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  if (!EstablishConnection(self)) {
    CloseConnection(ws);
    return NULL;
  }

  WebsocketNativeRecvLoop(ws);
  return NULL;
}
