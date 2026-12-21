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
 * @brief Shared WebsocketInterface implementation and RFC 6455 frame codec for the native backend. See
 *        websocket_native.h for the architecture overview.
 */

#include "src/ship/websocket/native/websocket_native.h"

#include <string.h>

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_malloc.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/common/string_util.h"
#include "src/ship/websocket/native/tls/tls.h"
#include "src/ship/websocket/websocket_write_queue.h"

/**
 * @brief How long the connection thread waits on the socket before it re-checks wr_queue and is_closed. Bounds the
 * latency of a Write() or Close() issued from another thread, since there is no separate wake-up signal
 */
#ifndef EEBUS_NATIVE_WS_IO_POLL_US
#define EEBUS_NATIVE_WS_IO_POLL_US 20000u
#endif

/**
 * @brief Upper bound on flushing queued frames (e.g. a Close echo) at teardown
 */
#define EEBUS_NATIVE_WS_FLUSH_TICKS (1000000u / EEBUS_NATIVE_WS_IO_POLL_US)

enum {
  kWsOpContinuation = 0x0,
  kWsOpText         = 0x1,
  kWsOpBinary       = 0x2,
  kWsOpClose        = 0x8,
  kWsOpPing         = 0x9,
  kWsOpPong         = 0xA,
};

enum {
  kReadFrameOk      = 0,
  kReadFrameIoError = -1,  // Socket error, peer closed or out of memory
  kReadFrameTooBig  = -2,  // The message would exceed EEBUS_NATIVE_WS_MAX_INPUT_MSG_SIZE
  kReadFrameInvalid = -3,  // The frame breaks RFC 6455 framing rules
};

typedef struct WsFrame {
  bool fin;
  uint8_t opcode;
  bool masked;       // The frame was masked on the wire, the payload is already unmasked
  uint8_t* payload;  // Unmasked, owned by the caller, NULL if len is 0
  size_t len;
} WsFrame;

static int ReadExact(WebsocketNative* ws, uint8_t* buf, size_t len);
static int IoWait(WebsocketNative* ws);
static int TxOutput(WebsocketNative* ws);
static void TxBufRelease(WebsocketNative* ws);
static int ReadFrameHeader(WebsocketNative* ws, WsFrame* frame);
static int ReadFramePayload(WebsocketNative* ws, WsFrame* frame);
static int ReadFrame(WebsocketNative* ws, WsFrame* frame);
static bool
IsValidFrameHeader(const WebsocketNative* ws, bool fin, uint8_t rsv, uint8_t opcode, bool masked, uint64_t len);
static void RxBufRelease(WebsocketNative* ws);
static bool HandleFrame(WebsocketNative* ws, const WsFrame* frame, bool* in_fragment);
static int32_t QueueFrame(WebsocketNative* ws, uint8_t opcode, const uint8_t* payload, size_t len);
static uint8_t* BuildFrame(WebsocketNative* ws, uint8_t opcode, const uint8_t* payload, size_t len, size_t* out_size);
static bool RxBufAppend(WebsocketNative* ws, const uint8_t* data, size_t len);
static void ReleaseFrame(WsFrame* frame);
static void IoFlush(WebsocketNative* ws);

EebusError WebsocketNativeConstruct(WebsocketNative* ws, bool is_server_role, WebsocketCallback cb, void* ctx) {
  ws->io             = NULL;
  ws->is_server_role = is_server_role;
  ws->callback       = cb;
  ws->ctx            = ctx;
  ws->wr_mutex       = NULL;
  ws->wr_queue       = NULL;
  ws->tx_buf         = NULL;
  ws->tx_buf_size    = 0;
  ws->tx_buf_off     = 0;
  ws->rx_buf         = NULL;
  ws->rx_buf_size    = 0;
  ws->is_ready       = false;
  ws->is_closed      = false;
  ws->close_error    = 0;
  ws->thread         = NULL;

  ws->peer_identity       = (WebsocketPeerIdentity){0};
  ws->peer_ski[0]         = '\0';
  ws->peer_fingerprint[0] = '\0';

  ws->wr_queue = WebsocketWriteQueueCreate();
  if (ws->wr_queue == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  // Created last: without it the construction did not finish, see WebsocketNativeDestruct()
  ws->wr_mutex = EebusMutexCreate();
  if (ws->wr_mutex == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  return kEebusErrorOk;
}

void WebsocketNativeStorePeerIdentity(WebsocketNative* ws, const char* ski, const char* fingerprint) {
  strncpy(ws->peer_ski, ski, sizeof(ws->peer_ski) - 1);
  ws->peer_ski[sizeof(ws->peer_ski) - 1] = '\0';

  strncpy(ws->peer_fingerprint, fingerprint, sizeof(ws->peer_fingerprint) - 1);
  ws->peer_fingerprint[sizeof(ws->peer_fingerprint) - 1] = '\0';

  ws->peer_identity.ski         = ws->peer_ski;
  ws->peer_identity.fingerprint = ws->peer_fingerprint;
}

const WebsocketPeerIdentity* WebsocketGetStoredPeerIdentity(const WebsocketObject* self) {
  if (self == NULL) {
    return NULL;
  }

  const WebsocketNative* const ws = (const WebsocketNative*)self;
  return &ws->peer_identity;
}

// Reads exactly len bytes. Returns 0 on success, -1 on EOF, an error or a closed connection
static int ReadExact(WebsocketNative* ws, uint8_t* buf, size_t len) {
  size_t received = 0;
  while (received < len) {
    const int ret = EEBUS_SOCKET_RECV(ws->io, buf + received, len - received);
    if (ret == kEebusSocketErrorTryAgain) {
      // Once active the socket is non-blocking: send the pending output while waiting for more input.
      // During the handshake the socket blocks and this does not occur.
      if (ws->is_ready && (IoWait(ws) != 0)) {
        return -1;
      }

      continue;
    }

    if (ret <= 0) {
      // EOF, a reset connection or a fatal error: stop reading
      return -1;
    }

    received += (size_t)ret;
  }

  return 0;
}

static int IoWait(WebsocketNative* ws) {
  if (ws->is_closed) {
    return -1;
  }

  const int pending = TxOutput(ws);
  if (pending < 0) {
    return -1;
  }

  EEBUS_SOCKET_WAIT(ws->io, pending != 0, EEBUS_NATIVE_WS_IO_POLL_US);
  return 0;
}

// Writes the queued frames to the connection until the queue is empty or a write would block. Returns 0 if nothing is
// left to write, 1 if output is pending because a write would block, or -1 on an error
static int TxOutput(WebsocketNative* ws) {
  for (;;) {
    if (ws->tx_buf == NULL) {
      WebsocketWriteMessage wr_msg = {0};
      if (!WebsocketWriteQueueReceive(ws->wr_queue, &wr_msg)) {
        return 0;
      }

      ws->tx_buf      = wr_msg.data;
      ws->tx_buf_size = wr_msg.data_size;
      ws->tx_buf_off  = 0;
    }

    while (ws->tx_buf_off < ws->tx_buf_size) {
      const int ret = EEBUS_SOCKET_SEND(ws->io, ws->tx_buf + ws->tx_buf_off, ws->tx_buf_size - ws->tx_buf_off);
      if (ret == kEebusSocketErrorTryAgain) {
        return 1;
      }

      if (ret <= 0) {
        return -1;
      }

      ws->tx_buf_off += (size_t)ret;
    }

    TxBufRelease(ws);
  }
}

// Releases the frame that is being written, if any
static void TxBufRelease(WebsocketNative* ws) {
  EEBUS_FREE(ws->tx_buf);
  ws->tx_buf      = NULL;
  ws->tx_buf_size = 0;
  ws->tx_buf_off  = 0;
}

int WebsocketNativeWriteExact(WebsocketNative* ws, const uint8_t* buf, size_t len) {
  size_t sent = 0;
  while (sent < len) {
    const int ret = EEBUS_SOCKET_SEND(ws->io, buf + sent, len - sent);
    if (ret == kEebusSocketErrorTryAgain) {
      continue;
    }

    if (ret <= 0) {
      return -1;
    }

    sent += (size_t)ret;
  }

  return 0;
}

int WebsocketNativeReadHeaderLine(WebsocketNative* ws, char* buf, size_t buf_size) {
  size_t n = 0;
  for (;;) {
    if ((n + 1) >= buf_size) {
      return -1;
    }

    uint8_t c;
    if (ReadExact(ws, &c, 1) != 0) {
      return -1;
    }

    if (c == '\n') {
      if ((n > 0) && (buf[n - 1] == '\r')) {
        n--;
      }

      buf[n] = '\0';
      return (int)n;
    }

    buf[n++] = (char)c;
  }
}

// Copies the value of a header into dst. Fails if it does not fit.
static int CopyHeaderValue(char* dst, size_t dst_size, const char* value) {
  if (strlen(value) >= dst_size) {
    return -1;
  }

  strcpy(dst, value);

  return 0;
}

// Takes one header line of the form "Name: value" into headers. The name is cut off from the value in line.
static int TakeHeader(char* line, WebsocketNativeUpgradeHeaders* headers) {
  char* const colon = strchr(line, ':');
  if (colon == NULL) {
    return 0;
  }

  *colon      = '\0';
  char* value = colon + 1;
  while (*value == ' ') {
    value++;
  }

  if (StringEqualsIgnoreCase(line, "Upgrade")) {
    headers->has_upgrade |= StringListHasTokenIgnoreCase(value, NATIVE_WS_HEADER_LIST_SEPARATORS, "websocket");
  } else if (StringEqualsIgnoreCase(line, "Connection")) {
    headers->has_connection |= StringListHasTokenIgnoreCase(value, NATIVE_WS_HEADER_LIST_SEPARATORS, "Upgrade");
  } else if (StringEqualsIgnoreCase(line, "Sec-WebSocket-Version")) {
    headers->has_version |= StringListHasTokenIgnoreCase(value, NATIVE_WS_HEADER_LIST_SEPARATORS, "13");
  } else if (StringEqualsIgnoreCase(line, "Sec-WebSocket-Protocol")) {
    headers->has_protocol
        |= StringListHasTokenIgnoreCase(value, NATIVE_WS_HEADER_LIST_SEPARATORS, NATIVE_WS_SHIP_SUBPROTOCOL);
  } else if (StringEqualsIgnoreCase(line, "Sec-WebSocket-Key")) {
    return CopyHeaderValue(headers->key, sizeof(headers->key), value);
  } else if (StringEqualsIgnoreCase(line, "Sec-WebSocket-Accept")) {
    return CopyHeaderValue(headers->accept, sizeof(headers->accept), value);
  }

  return 0;
}

int WebsocketNativeReadUpgradeHeaders(
    WebsocketNative* ws,
    char* line,
    size_t line_size,
    WebsocketNativeUpgradeHeaders* headers
) {
  memset(headers, 0, sizeof(*headers));

  for (;;) {
    const int n = WebsocketNativeReadHeaderLine(ws, line, line_size);
    if (n < 0) {
      return -1;
    }

    if (n == 0) {
      return 0;  // blank line: end of headers
    }

    if (TakeHeader(line, headers) != 0) {
      return -1;
    }
  }
}

int WebsocketNativeComputeAcceptKey(const char* ws_key, char* dst, size_t dst_size) {
  // The GUID that RFC 6455 section 1.3 fixes for Sec-WebSocket-Accept: base64(SHA-1(key + GUID))
  static const char kWebsocketAcceptGuid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

  // The base64 text of the 20-byte SHA-1 digest has 28 characters, and there is the NUL
  if ((ws_key == NULL) || (dst == NULL) || (dst_size < 29)) {
    return -1;
  }

  const char* const concat = StringFmtSprintf("%s%s", ws_key, kWebsocketAcceptGuid);
  if (concat == NULL) {
    return -1;
  }

  uint8_t digest[20];
  const int ret = TlsSha1((const uint8_t*)concat, strlen(concat), digest);
  StringDelete((char*)concat);

  size_t olen = 0;
  if ((ret != 0) || (TlsBase64Encode(dst, dst_size, &olen, digest, sizeof(digest)) != 0)) {
    return -1;
  }

  dst[olen] = '\0';
  return 0;
}

int WebsocketNativeGenerateKey(char* dst, size_t dst_size) {
  uint8_t raw[16];
  if (TlsRandom(raw, sizeof(raw)) != 0) {
    return -1;
  }

  size_t olen = 0;
  if ((TlsBase64Encode(dst, dst_size, &olen, raw, sizeof(raw)) != 0) || (olen >= dst_size)) {
    return -1;
  }

  dst[olen] = '\0';
  return 0;
}

int WebsocketNativeActivate(WebsocketNative* ws) {
  if (EEBUS_SOCKET_SET_NONBLOCK(ws->io) != 0) {
    return -1;
  }

  ws->is_ready = true;
  return 0;
}

void WebsocketNativeSetSocket(WebsocketNative* ws, EebusSocketObject* socket) {
  ws->io = socket;
}

bool WebsocketNativeStartTls(
    WebsocketNative* ws,
    const TlsCertificateObject* tls_cert,
    TlsPeerCallback peer_cb,
    void* peer_ctx
) {
  EebusSocketObject* const tls = TlsConnect(ws->io, tls_cert, ws->is_server_role, peer_cb, peer_ctx, &ws->is_closed);
  if (tls == NULL) {
    return false;
  }

  // Close() uses ws->io under the mutex, so it never sees the socket after the TLS connection took it over
  EEBUS_MUTEX_LOCK(ws->wr_mutex);
  ws->io = tls;
  EEBUS_MUTEX_UNLOCK(ws->wr_mutex);

  return true;
}

void WebsocketNativeCloseSocket(WebsocketNative* ws) {
  if (ws->io != NULL) {
    EEBUS_SOCKET_CLOSE(ws->io);
  }
}

void WebsocketNativeFireCallback(WebsocketNative* ws, WebsocketCallbackType type, const void* in, size_t size) {
  if (ws->callback != NULL) {
    ws->callback(type, in, size, ws->ctx);
  }
}

void WebsocketNativeReportError(WebsocketNative* ws, const char* msg) {
  WebsocketNativeFireCallback(ws, kWebsocketCallbackTypeError, msg, strlen(msg));
}

void WebsocketNativeRecvLoop(WebsocketNative* ws) {
  bool in_fragment     = false;  // A fragmented message is being received
  bool should_continue = true;

  while (should_continue && !ws->is_closed) {
    // Send responses composed by the previous callback right away rather
    // than only once the next read would block
    if (TxOutput(ws) < 0) {
      break;
    }

    WsFrame frame;
    const int read_ret = ReadFrame(ws, &frame);
    if (read_ret == kReadFrameTooBig) {
      RxBufRelease(ws);
      WebsocketNativeReportError(ws, "Message exceeds maximum size");
      break;
    }

    if (read_ret == kReadFrameInvalid) {
      WebsocketNativeReportError(ws, "Websocket protocol violation");
      break;
    }

    if (read_ret != kReadFrameOk) {
      break;
    }

    should_continue = HandleFrame(ws, &frame, &in_fragment);
    ReleaseFrame(&frame);
  }

  RxBufRelease(ws);

  IoFlush(ws);

  EEBUS_MUTEX_LOCK(ws->wr_mutex);
  const bool already_closed = ws->is_closed;
  ws->is_closed             = true;
  if (!already_closed) {
    WebsocketNativeCloseSocket(ws);
  }

  EEBUS_MUTEX_UNLOCK(ws->wr_mutex);

  if (!already_closed) {
    WebsocketNativeFireCallback(ws, kWebsocketCallbackTypeClose, NULL, 0);
  }
}

// Reads the header of a frame up to its length, which is 2 to 10 bytes, checks it and sets everything in the frame but
// the payload
static int ReadFrameHeader(WebsocketNative* ws, WsFrame* frame) {
  uint8_t hdr[2];
  if (ReadExact(ws, hdr, sizeof(hdr)) != 0) {
    return kReadFrameIoError;
  }

  frame->fin    = (hdr[0] & 0x80) != 0;
  frame->opcode = hdr[0] & 0x0F;
  frame->masked = (hdr[1] & 0x80) != 0;
  uint64_t len  = hdr[1] & 0x7F;

  if (!IsValidFrameHeader(ws, frame->fin, hdr[0] & 0x70, frame->opcode, frame->masked, len)) {
    return kReadFrameInvalid;
  }

  if (len == 126) {
    uint8_t ext[2];
    if (ReadExact(ws, ext, sizeof(ext)) != 0) {
      return kReadFrameIoError;
    }

    len = ((uint64_t)ext[0] << 8) | ext[1];
  } else if (len == 127) {
    uint8_t ext[8];
    if (ReadExact(ws, ext, sizeof(ext)) != 0) {
      return kReadFrameIoError;
    }

    len = 0;
    for (size_t i = 0; i < sizeof(ext); i++) {
      len = (len << 8) | ext[i];
    }
  }

  // Bound the frame length on its own first so that the sum below cannot overflow
  if ((len > EEBUS_NATIVE_WS_MAX_INPUT_MSG_SIZE) || ((ws->rx_buf_size + len) > EEBUS_NATIVE_WS_MAX_INPUT_MSG_SIZE)) {
    return kReadFrameTooBig;
  }

  frame->len = (size_t)len;
  return kReadFrameOk;
}

// Reads the mask key, if the frame has one, and the payload into a new buffer, which the caller owns, and unmasks it.
// frame->payload stays NULL if the payload is empty or on a failure.
static int ReadFramePayload(WebsocketNative* ws, WsFrame* frame) {
  uint8_t mask_key[4] = {0, 0, 0, 0};
  if (frame->masked) {
    if (ReadExact(ws, mask_key, sizeof(mask_key)) != 0) {
      return kReadFrameIoError;
    }
  }

  if (frame->len == 0) {
    return kReadFrameOk;
  }

  uint8_t* const payload = (uint8_t*)EEBUS_MALLOC(frame->len);
  if (payload == NULL) {
    return kReadFrameIoError;
  }

  if (ReadExact(ws, payload, frame->len) != 0) {
    EEBUS_FREE(payload);
    return kReadFrameIoError;
  }

  if (frame->masked) {
    for (size_t i = 0; i < frame->len; i++) {
      payload[i] ^= mask_key[i % 4];
    }
  }

  frame->payload = payload;
  return kReadFrameOk;
}

static int ReadFrame(WebsocketNative* ws, WsFrame* frame) {
  memset(frame, 0, sizeof(*frame));

  const int ret = ReadFrameHeader(ws, frame);
  if (ret != kReadFrameOk) {
    return ret;
  }

  return ReadFramePayload(ws, frame);
}

static bool
IsValidFrameHeader(const WebsocketNative* ws, bool fin, uint8_t rsv, uint8_t opcode, bool masked, uint64_t len) {
  // No extension is negotiated, so the RSV bits must be 0 (§5.2)
  if (rsv != 0) {
    return false;
  }

  // A client masks every frame it sends and a server never does, so frames received by a server must be masked (§5.1)
  if (masked != ws->is_server_role) {
    return false;
  }

  // SHIP sends its messages in binary frames only, so a text frame is invalid, as any other unknown opcode is
  switch (opcode) {
    case kWsOpContinuation:
    case kWsOpBinary: return true;

    // Control frames are not fragmented and carry at most 125 bytes (§5.5)
    case kWsOpClose:
    case kWsOpPing:
    case kWsOpPong: return fin && (len <= 125);

    default: return false;
  }
}

static void RxBufRelease(WebsocketNative* ws) {
  EEBUS_FREE(ws->rx_buf);
  ws->rx_buf      = NULL;
  ws->rx_buf_size = 0;
}

// Handles one received frame. in_fragment tells whether a fragmented message is being received. Returns true to go on
// receiving, false to stop.
static bool HandleFrame(WebsocketNative* ws, const WsFrame* frame, bool* in_fragment) {
  switch (frame->opcode) {
    case kWsOpPing: QueueFrame(ws, kWsOpPong, frame->payload, frame->len); return true;

    case kWsOpPong: return true;

    case kWsOpClose:
      // Echo the close frame back (RFC 6455 §5.5.1), then stop
      QueueFrame(ws, kWsOpClose, frame->payload, frame->len);
      return false;

    // IsValidFrameHeader() let only the data frames (continuation and binary) through besides the control ones
    default:
      // A continuation is only valid inside a fragmented message and a new message must not start inside one (§5.4)
      if ((frame->opcode == kWsOpContinuation) != *in_fragment) {
        WebsocketNativeReportError(ws, "Websocket protocol violation");
        return false;
      }

      *in_fragment = !frame->fin;
      if (!RxBufAppend(ws, frame->payload, frame->len)) {
        // The message is incomplete, so it must not reach the read callback
        WebsocketNativeReportError(ws, "Out of memory");
        return false;
      }

      if (frame->fin) {
        WebsocketNativeFireCallback(ws, kWebsocketCallbackTypeRead, ws->rx_buf, ws->rx_buf_size);
        RxBufRelease(ws);
      }

      return true;
  }
}

static int32_t QueueFrame(WebsocketNative* ws, uint8_t opcode, const uint8_t* payload, size_t len) {
  size_t frame_size    = 0;
  uint8_t* const frame = BuildFrame(ws, opcode, payload, len, &frame_size);
  if (frame == NULL) {
    return 0;
  }

  if (WebsocketWriteQueueSend(ws->wr_queue, frame, frame_size) != kEebusErrorOk) {
    EEBUS_FREE(frame);
    return 0;
  }

  return (int32_t)len;
}

static uint8_t* BuildFrame(WebsocketNative* ws, uint8_t opcode, const uint8_t* payload, size_t len, size_t* out_size) {
  uint8_t header[14];
  size_t header_len = 0;

  header[header_len++] = (uint8_t)(0x80 | (opcode & 0x0F));  // FIN=1, unfragmented

  const bool mask     = !ws->is_server_role;
  uint8_t mask_key[4] = {0, 0, 0, 0};

  if (len < 126) {
    header[header_len++] = (uint8_t)((mask ? 0x80 : 0x00) | len);
  } else if (len <= 0xFFFFu) {
    header[header_len++] = (uint8_t)((mask ? 0x80 : 0x00) | 126);
    header[header_len++] = (uint8_t)((len >> 8) & 0xFF);
    header[header_len++] = (uint8_t)(len & 0xFF);
  } else {
    header[header_len++] = (uint8_t)((mask ? 0x80 : 0x00) | 127);
    for (int i = 7; i >= 0; i--) {
      header[header_len++] = (uint8_t)((((uint64_t)len) >> (i * 8)) & 0xFF);
    }
  }

  if (mask) {
    if (TlsRandom(mask_key, sizeof(mask_key)) != 0) {
      return NULL;
    }

    memcpy(header + header_len, mask_key, sizeof(mask_key));
    header_len += sizeof(mask_key);
  }

  uint8_t* const frame = (uint8_t*)EEBUS_MALLOC(header_len + len);
  if (frame == NULL) {
    return NULL;
  }

  memcpy(frame, header, header_len);
  if (len > 0) {
    if (mask) {
      for (size_t i = 0; i < len; i++) {
        frame[header_len + i] = payload[i] ^ mask_key[i % 4];
      }
    } else {
      memcpy(frame + header_len, payload, len);
    }
  }

  *out_size = header_len + len;
  return frame;
}

// Appends the payload of a frame to the message being received. Returns false if there is no memory for it, and then
// the message is incomplete
static bool RxBufAppend(WebsocketNative* ws, const uint8_t* data, size_t len) {
  if ((data == NULL) || (len == 0)) {
    return true;
  }

  uint8_t* const nb = (uint8_t*)EEBUS_MALLOC(ws->rx_buf_size + len);
  if (nb == NULL) {
    return false;
  }

  if (ws->rx_buf != NULL) {
    memcpy(nb, ws->rx_buf, ws->rx_buf_size);
  }

  memcpy(nb + ws->rx_buf_size, data, len);

  EEBUS_FREE(ws->rx_buf);
  ws->rx_buf = nb;
  ws->rx_buf_size += len;

  return true;
}

static void ReleaseFrame(WsFrame* frame) {
  EEBUS_FREE(frame->payload);
  frame->payload = NULL;
}

static void IoFlush(WebsocketNative* ws) {
  for (unsigned i = 0; i < EEBUS_NATIVE_WS_FLUSH_TICKS; i++) {
    if (TxOutput(ws) <= 0) {
      break;
    }

    EEBUS_SOCKET_WAIT(ws->io, true, EEBUS_NATIVE_WS_IO_POLL_US);
  }

  TxBufRelease(ws);
}

void WebsocketNativeDestruct(WebsocketObject* self) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  // Close the connection if the caller did not, which makes the connection thread return: Close() shuts the socket
  // down during the handshake, and the thread notices is_closed once the connection is active. The mutex is the last
  // member that WebsocketNativeConstruct() creates: without it the construction failed and no thread was started
  if (ws->wr_mutex != NULL) {
    WebsocketNativeClose(self, 1000, "destruct");
  }

  if (ws->thread != NULL) {
    EEBUS_THREAD_JOIN(ws->thread);
    EebusThreadDelete(ws->thread);
    ws->thread = NULL;
  }

  if (ws->wr_queue != NULL) {
    WebsocketWriteQueueDelete(ws->wr_queue);
    ws->wr_queue = NULL;
  }

  // The TLS connection deletes the socket that it wraps
  EebusSocketDelete(ws->io);
  ws->io = NULL;

  EebusMutexDelete(ws->wr_mutex);
  ws->wr_mutex = NULL;

  EEBUS_FREE(ws->rx_buf);
  ws->rx_buf      = NULL;
  ws->rx_buf_size = 0;

  TxBufRelease(ws);
}

int32_t WebsocketNativeWrite(WebsocketObject* self, const uint8_t* msg, size_t msg_size) {
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  if (ws->is_closed) {
    return 0;
  }

  // The frame is built outside of the lock, which only has to cover the check and the insertion. The check above only
  // spares the work for a connection that is closed already, the one under the lock decides
  size_t frame_size    = 0;
  uint8_t* const frame = BuildFrame(ws, kWsOpBinary, msg, msg_size, &frame_size);
  if (frame == NULL) {
    return 0;
  }

  // The same lock as WebsocketNativeClose(), which queues the Close frame and then sets is_closed: a data frame is
  // never queued behind it (RFC 6455, section 5.5.1)
  EebusError send_err = kEebusErrorNoChange;  // Nothing is queued on a closed connection

  EEBUS_MUTEX_LOCK(ws->wr_mutex);
  if (!ws->is_closed) {
    send_err = WebsocketWriteQueueSend(ws->wr_queue, frame, frame_size);
  }

  EEBUS_MUTEX_UNLOCK(ws->wr_mutex);

  if (send_err != kEebusErrorOk) {
    EEBUS_FREE(frame);
    return 0;
  }

  // The frame is written by the connection thread, so a write from within the read callback never blocks on the
  // socket. A client may write before its handshake is done, the frame then waits in the queue
  return (int32_t)msg_size;
}

void WebsocketNativeClose(WebsocketObject* self, int32_t close_code, const char* reason) {
  UNUSED(reason);
  WebsocketNative* const ws = WEBSOCKET_NATIVE(self);

  EEBUS_MUTEX_LOCK(ws->wr_mutex);

  if (ws->is_closed) {
    EEBUS_MUTEX_UNLOCK(ws->wr_mutex);
    return;
  }

  ws->close_error = close_code;

  if (ws->is_ready) {
    const uint8_t code_be[2] = {(uint8_t)((close_code >> 8) & 0xFF), (uint8_t)(close_code & 0xFF)};

    // Queued before is_closed is set, so the connection thread cannot end its loop before the frame is there. It sends
    // the frame within one poll interval (see IoFlush()) and leaves the socket open, which WebsocketNativeDestruct()
    // deletes, so there is no direct write and no shutdown() here
    QueueFrame(ws, kWsOpClose, code_be, sizeof(code_be));
    ws->is_closed = true;
    EEBUS_MUTEX_UNLOCK(ws->wr_mutex);
    return;
  }

  ws->is_closed = true;

  if (ws->io != NULL) {
    EEBUS_SOCKET_SHUTDOWN(ws->io);
  }

  EEBUS_MUTEX_UNLOCK(ws->wr_mutex);
}

bool WebsocketNativeIsClosed(const WebsocketObject* self) {
  return WEBSOCKET_NATIVE(self)->is_closed;
}

int32_t WebsocketNativeGetCloseError(const WebsocketObject* self) {
  return WEBSOCKET_NATIVE(self)->close_error;
}

void WebsocketNativeScheduleWrite(WebsocketObject* self) {
  UNUSED(self);
  // Not used within the native backend; writes are handled by the connection thread
}
