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
 * @brief Lightweight native Websocket implementation — the connection type (WebsocketNative), its configuration macros
 *        and the functions of websocket_native.c shared by the server (http_server_native.c) and the client
 *        (websocket_client_native.c).
 *
 * Unlike the libwebsockets backend, this one talks to the network directly through the EebusSocketObject that
 * EebusSocketCreateConnection() and EebusSocketCreateListener() make (see eebus_socket.h, the library has them on lwIP,
 * POSIX and Winsock sockets) and hand-rolls the Websocket (RFC 6455) handshake and framing. The TLS connection that
 * TlsConnect() makes (mbedTLS or OpenSSL) is such a socket too, so after the TLS handshake the code reads and writes
 * the TLS connection exactly as it did the plain socket.
 * There is no event loop: each connection owns ONE thread that reads frames and also writes everything queued by
 * Write()/Close(). During the TLS handshake and Websocket upgrade the socket is blocking and used directly; once
 * established (WebsocketNativeActivate()) it is set non-blocking and the thread waits on the socket with a short
 * timeout, sending queued frames (data, Ping/Pong and Close alike) as the socket accepts them.
 * Why one thread: ship_connection.c/SPINE compose and send a response from *inside* the read callback, i.e. on the
 * receive thread, so a blocking Write() there could never get back to reading, which the peer needs to free TCP window
 * space. With a single thread only that thread reads and writes the connection after the handshake, so wr_mutex only
 * guards the close bookkeeping, and Close() and Destruct() never wait for a stalled write.
 *
 * SHIP transport requirements this backend covers:
 *   - Binary frames only, "ship" subprotocol.
 *   - Mutual TLS with self-signed certificates, peer identity verified by
 *     comparing the certificate's Subject Key Identifier (SKI), not a CA
 *     chain (see the peer callback of TlsConnect()).
 *   - Ping answered with Pong, Close answered with an echoed Close.
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_NATIVE_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_NATIVE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/common/api/eebus_queue_interface.h"
#include "src/common/api/eebus_thread_interface.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_mutex/eebus_mutex.h"
#include "src/common/eebus_socket/eebus_socket_interface.h"
#include "src/ship/api/http_server_interface.h"
#include "src/ship/api/tls_certificate_interface.h"
#include "src/ship/websocket/native/tls/tls.h"
#include "src/ship/websocket/websocket.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Websocket subprotocol of SHIP (Sec-WebSocket-Protocol) */
#define NATIVE_WS_SHIP_SUBPROTOCOL "ship"

/** @brief Separators of the items in the value of an HTTP header that is a list, e.g. "keep-alive, Upgrade" */
#define NATIVE_WS_HEADER_LIST_SEPARATORS ", \t"

/** @brief Size of the Sec-WebSocket-Key value with its NUL: the 24 characters of a base64 encoded 16-byte nonce */
#define NATIVE_WS_KEY_SIZE 25u

/** @brief Size of the Sec-WebSocket-Accept value with its NUL: the 28 characters of a base64 encoded SHA-1 */
#define NATIVE_WS_ACCEPT_SIZE 29u

/**
 * @brief The headers of an upgrade request or response (RFC 6455, section 4) that the server and the client check
 */
typedef struct WebsocketNativeUpgradeHeaders {
  bool has_upgrade;                   /**< Upgrade: websocket */
  bool has_connection;                /**< Connection: Upgrade */
  bool has_version;                   /**< Sec-WebSocket-Version: 13 */
  bool has_protocol;                  /**< Sec-WebSocket-Protocol: ship */
  char key[NATIVE_WS_KEY_SIZE];       /**< Sec-WebSocket-Key, empty if there is none */
  char accept[NATIVE_WS_ACCEPT_SIZE]; /**< Sec-WebSocket-Accept, empty if there is none */
} WebsocketNativeUpgradeHeaders;

/**
 * @brief Size limit in bytes of a received message: of a frame, and of a fragmented message reassembled from its
 *        frames. A larger one closes the connection with an error.
 */
#ifndef EEBUS_NATIVE_WS_MAX_INPUT_MSG_SIZE
#define EEBUS_NATIVE_WS_MAX_INPUT_MSG_SIZE (64u * 1024u)
#endif

/**
 * @brief Longest single line in bytes that is buffered while parsing the HTTP upgrade request or response (the
 *        request or status line, or one header line). SHIP handshakes carry only a handful of short, fixed headers,
 *        so this is generous headroom, not a protocol limit.
 */
#ifndef EEBUS_NATIVE_WS_MAX_HEADER_LINE
#define EEBUS_NATIVE_WS_MAX_HEADER_LINE 512u
#endif

/** @brief Timeout in milliseconds of the TCP connect of the client, see EebusSocketCreateConnection() */
#ifndef EEBUS_NATIVE_WS_CONNECT_TIMEOUT_MS
#define EEBUS_NATIVE_WS_CONNECT_TIMEOUT_MS 10000u
#endif

typedef struct WebsocketNative WebsocketNative;

/**
 * @brief Base "class" of WebsocketClientNative and WebsocketServerNative: a TLS+TCP Websocket connection
 */
struct WebsocketNative {
  /** Implements the Websocket Interface */
  WebsocketObject obj;

  /**
   * What the connection reads and writes, owned and deleted by WebsocketNativeDestruct(), NULL if there is none. It is
   * the plain socket until WebsocketNativeStartTls() is done and the TLS connection that wraps the socket after it.
   */
  EebusSocketObject* io;

  WebsocketPeerIdentity peer_identity;
  char peer_ski[SKI_SIZE + 1];
  char peer_fingerprint[HTTP_SERVER_PEER_FINGERPRINT_SIZE];

  bool is_server_role; /**< True: outgoing frames are not masked and the frames of the peer are masked */

  WebsocketCallback callback; /**< Receives the read, error and close events, NULL while there is none */
  void* ctx;                  /**< Passed to callback */

  /**
   * Guards the close bookkeeping (is_closed and io) only. Once the connection is ready, the connection thread alone
   * reads and writes it.
   */
  EebusMutexObject* wr_mutex;

  EebusQueueObject* wr_queue; /**< Frames waiting to be written by the connection thread */

  uint8_t* tx_buf;    /**< Frame being written by the connection thread, kept until it is fully written */
  size_t tx_buf_size; /**< Size of tx_buf */
  size_t tx_buf_off;  /**< Bytes of tx_buf that are already written */

  uint8_t* rx_buf;    /**< Reassembly buffer of the message being received, NULL if there is none */
  size_t rx_buf_size; /**< Bytes in rx_buf */

  /** True once the TLS handshake and the Websocket upgrade are done and the socket is non-blocking */
  volatile bool is_ready;

  volatile bool is_closed; /**< True once the connection is closed, which Close() can do from another thread */
  int32_t close_error;     /**< Close code of the connection, see WebsocketNativeGetCloseError() */

  EebusThreadObject* thread; /**< Thread of the connection, which receives and sends all of its frames */
};

#define WEBSOCKET_NATIVE(obj) ((WebsocketNative*)(obj))

/** @brief Returns the peer certificate fingerprint, or NULL if it has not been stored. */
static inline const char* WebsocketNativeGetPeerFingerprint(const WebsocketNative* ws) {
  return (ws->peer_fingerprint[0] == '\0') ? NULL : ws->peer_fingerprint;
}

/** @brief Returns the peer SKI, or NULL if it has not been stored. */
static inline const char* WebsocketNativeGetPeerSki(const WebsocketNative* ws) {
  return (ws->peer_ski[0] == '\0') ? NULL : ws->peer_ski;
}

/**
 * @brief Initializes every member of *ws, except the "virtual functions table" that the caller sets afterwards, and
 *        creates the write queue and the mutex. Does not touch the network. The socket comes later, see
 *        WebsocketNativeSetSocket(), and the connection thread runs the TLS handshake on it, see
 *        WebsocketNativeStartTls(). On failure ws->wr_queue and ws->wr_mutex hold what was created so far (NULL
 *        otherwise). Nothing is released there: the caller destructs the connection with WebsocketNativeDestruct(),
 *        which copes with the members that were not created, and frees *ws.
 * @param[out] ws Connection to construct
 * @param is_server_role true for the server role (never masks outgoing frames)
 * @param cb Callback for read, error and close events
 * @param ctx Passed to cb
 * @return kEebusErrorOk on success, kEebusErrorMemoryAllocate if an allocation failed
 */
EebusError WebsocketNativeConstruct(WebsocketNative* ws, bool is_server_role, WebsocketCallback cb, void* ctx);

/**
 * @brief Copies the certificate identity supplied to the TLS peer callback.
 * @param ws Connection object
 * @param ski SKI of the peer certificate
 * @param fingerprint Fingerprint of the peer certificate
 */
void WebsocketNativeStorePeerIdentity(WebsocketNative* ws, const char* ski, const char* fingerprint);

/**
 * @brief Writes exactly @p len bytes on the still-blocking socket. For the handshake phase only.
 * @param ws Connection to write to
 * @param buf Data to write
 * @param len Number of bytes to write
 * @return 0 on success, -1 on an error
 */
int WebsocketNativeWriteExact(WebsocketNative* ws, const uint8_t* buf, size_t len);

/**
 * @brief Reads one line into buf, NUL-terminated, with a trailing "\r" stripped.
 * @param ws Connection to read from
 * @param[out] buf Receives the line
 * @param buf_size Size of buf
 * @return Line length excluding the NUL (0 for the blank line ending the headers), or -1 on error or overflow
 */
int WebsocketNativeReadHeaderLine(WebsocketNative* ws, char* buf, size_t buf_size);

/**
 * @brief Reads the headers of an upgrade request or response, up to and including the blank line that ends them
 *
 * The names of the headers and the items of their values are compared ignoring the case. A header that is a list of
 * items counts if one of them is the expected one, and one that comes in several lines adds up. Of the key and the
 * accept value the last one is kept.
 *
 * @param ws Connection to read from
 * @param line Buffer for one header line
 * @param line_size Size of line
 * @param[out] headers Receives the headers
 * @return 0 on success, or -1 on an error, a line that does not fit into line or a key or accept value that is longer
 *         than its buffer
 */
int WebsocketNativeReadUpgradeHeaders(
    WebsocketNative* ws,
    char* line,
    size_t line_size,
    WebsocketNativeUpgradeHeaders* headers
);

/**
 * @brief Computes the RFC 6455 Sec-WebSocket-Accept value for a Sec-WebSocket-Key
 * @param ws_key Sec-WebSocket-Key, a NUL-terminated string
 * @param[out] dst Receives the base64 accept value, NUL-terminated. Unchanged on failure.
 * @param dst_size Size of dst, at least 29
 * @return 0 on success, -1 on a wrong argument, if the digest could not be computed or if memory allocation failed
 */
int WebsocketNativeComputeAcceptKey(const char* ws_key, char* dst, size_t dst_size);

/**
 * @brief Generates a Sec-WebSocket-Key for the client role: 16 random bytes, base64 encoded
 * @param[out] dst Receives the key
 * @param dst_size Size of dst, at least 25
 * @return 0 on success, -1 if the RNG is not available
 */
int WebsocketNativeGenerateKey(char* dst, size_t dst_size);

/**
 * @brief Switches the socket to non-blocking and sets ws->is_ready. Call it after the TLS handshake and the Websocket
 *        upgrade, before the receive loop.
 * @param ws Connection with a socket
 * @return 0 on success, -1 on a failure, and then the connection stays blocking and not ready
 */
int WebsocketNativeActivate(WebsocketNative* ws);

/**
 * @brief Gives the connection its connected or accepted socket, which it owns from now on: it closes it with
 *        WebsocketNativeCloseSocket() and deletes it in WebsocketNativeDestruct(). Call at most once. The client calls
 *        it with ws->wr_mutex held, as Close() reads ws->io under that mutex.
 * @param ws Connection
 * @param socket Socket
 */
void WebsocketNativeSetSocket(WebsocketNative* ws, EebusSocketObject* socket);

/**
 * @brief Runs the TLS handshake on the socket of the connection, see TlsConnect(). On success the connection reads and
 *        writes the TLS connection from now on, which owns the socket. Close() ends a handshake that is still running,
 *        and the handshake then fails. On failure the socket is unchanged.
 * @param ws Connection with a socket, see WebsocketNativeSetSocket()
 * @param tls_cert Own certificate and private key, only used within the call
 * @param peer_cb Receives the SKI and the certificate fingerprint of the peer in the middle of the handshake, a
 *        non-zero result aborts it, see TlsConnect(). Can be NULL.
 * @param peer_ctx Passed to @p peer_cb
 * @return true if the handshake succeeded, false otherwise
 */
bool WebsocketNativeStartTls(
    WebsocketNative* ws,
    const TlsCertificateObject* tls_cert,
    TlsPeerCallback peer_cb,
    void* peer_ctx
);

/**
 * @brief Closes the socket or the TLS connection, which stays valid until WebsocketNativeDestruct(), which deletes it.
 *        Does nothing if there is none. Hold ws->wr_mutex.
 * @param ws Connection
 */
void WebsocketNativeCloseSocket(WebsocketNative* ws);

/**
 * @brief Calls the callback of the connection. Does nothing without a callback, as the server has none until it is
 *        attached.
 * @param ws Connection
 * @param type Type of the event
 * @param in Data of the event, or NULL
 * @param size Size of @p in
 */
void WebsocketNativeFireCallback(WebsocketNative* ws, WebsocketCallbackType type, const void* in, size_t size);

/**
 * @brief Reports an error to the connection's callback as kWebsocketCallbackTypeError. Does nothing without a callback.
 * @param ws Connection
 * @param msg Description of the error, a NUL-terminated string
 */
void WebsocketNativeReportError(WebsocketNative* ws, const char* msg);

/**
 * @brief Body of the thread of the connection: reads and reassembles frames, drains the write queue, answers Ping and
 *        Close, and reports the events through ws->callback. Returns once the connection is closed.
 * @param ws Activated connection, see WebsocketNativeActivate()
 */
void WebsocketNativeRecvLoop(WebsocketNative* ws);

/**
 * @brief WebsocketInterface::destruct for the subclasses. Closes the connection, joins the thread and releases what
 *        WebsocketNative owns, but not the object itself or the fields of the subclass. Also works on a connection
 *        whose construction failed: it skips the steps that need members that do not exist.
 * @param self Connection
 */
void WebsocketNativeDestruct(WebsocketObject* self);

/**
 * @brief WebsocketInterface::write for the subclasses. Queues @p msg as one binary frame.
 * @param self Connection
 * @param msg Message
 * @param msg_size Size of @p msg
 * @return msg_size on success, 0 if the queue is full or the connection is closed
 */
int32_t WebsocketNativeWrite(WebsocketObject* self, const uint8_t* msg, size_t msg_size);

/**
 * @brief WebsocketInterface::close for the subclasses. Marks the connection closed and queues a Close frame.
 * @param self Connection
 * @param close_code Close status code
 * @param reason Not used
 */
void WebsocketNativeClose(WebsocketObject* self, int32_t close_code, const char* reason);

/**
 * @brief WebsocketInterface::is_closed for the subclasses
 * @param self Connection
 * @return true if the connection is closed
 */
bool WebsocketNativeIsClosed(const WebsocketObject* self);

/**
 * @brief WebsocketInterface::get_close_error for the subclasses
 * @param self Connection
 * @return The close code the connection was closed with
 */
int32_t WebsocketNativeGetCloseError(const WebsocketObject* self);

/**
 * @brief WebsocketInterface::schedule_write for the subclasses. Does nothing, the connection thread does all writes.
 * @param self Connection
 */
void WebsocketNativeScheduleWrite(WebsocketObject* self);

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_WEBSOCKET_NATIVE_H_
