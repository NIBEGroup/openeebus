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
 * @brief mbedTLS implementation of the TLS connection, provides TlsConnect(), see tls.h
 */

#include "src/ship/websocket/native/tls/tls.h"

#include <mbedtls/base64.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/string_util.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_mbedtls_version.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_rng_mbedtls.h"
#include "src/ship/websocket/native/tls/tls_peer.h"

/**
 * One TLS connection: the socket and the mbedTLS state on top of it. Implements the EebusSocket Interface.
 */
typedef struct TlsMbedtls {
  /** Implements the EebusSocket Interface */
  EebusSocketObject obj;

  EebusSocketObject* socket; /**< Socket the TLS records are sent and received on, owned once TlsConnect() succeeded */
  mbedtls_ssl_context ssl;
  mbedtls_ssl_config conf;
  mbedtls_x509_crt own_cert;
  mbedtls_pk_context own_pk;
  TlsPeerCallback peer_cb;
  void* peer_ctx;
} TlsMbedtls;

/**
 * @brief TlsMbedtls pointer typecast
 */
#define TLS_MBEDTLS(obj) ((TlsMbedtls*)(obj))

static void Destruct(EebusSocketObject* self);
static int TlsMbedtlsConfigure(TlsMbedtls* tls, const TlsCertificateObject* tls_cert, bool is_server_role);
static int PeerCertVerify(void* p, mbedtls_x509_crt* crt, int depth, uint32_t* flags);
static int TlsMbedtlsHandshake(TlsMbedtls* tls, const volatile bool* cancel);
static int Accept(EebusSocketObject* self, EebusSocketObject** client);
static int SetNonblock(EebusSocketObject* self);
static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us);
static int Recv(EebusSocketObject* self, uint8_t* buf, size_t len);
static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len);
static void Shutdown(EebusSocketObject* self);
static void Close(EebusSocketObject* self);

static const EebusSocketInterface kTlsMbedtlsMethods = {
    .destruct            = Destruct,
    .socket_accept       = Accept,
    .socket_set_nonblock = SetNonblock,
    .socket_wait         = Wait,
    .socket_recv         = Recv,
    .socket_send         = Send,
    .socket_shutdown     = Shutdown,
    .socket_close        = Close,
};

static EebusError TlsMbedtlsConstruct(
    TlsMbedtls* self,
    EebusSocketObject* socket,
    const TlsCertificateObject* tls_cert,
    bool is_server_role,
    TlsPeerCallback peer_cb,
    void* peer_ctx
) {
  // Set the "virtual functions table" first, then initialize each member
  EEBUS_SOCKET_INTERFACE(self) = &kTlsMbedtlsMethods;

  self->socket = socket;
  mbedtls_ssl_init(&self->ssl);
  mbedtls_ssl_config_init(&self->conf);
  mbedtls_x509_crt_init(&self->own_cert);
  mbedtls_pk_init(&self->own_pk);
  self->peer_cb  = peer_cb;
  self->peer_ctx = peer_ctx;

  return (TlsMbedtlsConfigure(self, tls_cert, is_server_role) == 0) ? kEebusErrorOk : kEebusErrorInit;
}

EebusSocketObject* TlsConnect(
    EebusSocketObject* socket,
    const TlsCertificateObject* tls_cert,
    bool is_server_role,
    TlsPeerCallback peer_cb,
    void* peer_ctx,
    const volatile bool* cancel
) {
  TlsMbedtls* const tls = (TlsMbedtls*)EEBUS_MALLOC(sizeof(TlsMbedtls));
  if (tls == NULL) {
    return NULL;
  }

  if ((TlsMbedtlsConstruct(tls, socket, tls_cert, is_server_role, peer_cb, peer_ctx) != kEebusErrorOk)
      || (TlsMbedtlsHandshake(tls, cancel) != 0)) {
    // The socket stays with the caller
    tls->socket = NULL;
    EebusSocketDelete(EEBUS_SOCKET_OBJECT(tls));
    return NULL;
  }

  return EEBUS_SOCKET_OBJECT(tls);
}

static void Destruct(EebusSocketObject* self) {
  TlsMbedtls* const tls = TLS_MBEDTLS(self);

  mbedtls_ssl_free(&tls->ssl);
  mbedtls_ssl_config_free(&tls->conf);
  mbedtls_pk_free(&tls->own_pk);
  mbedtls_x509_crt_free(&tls->own_cert);

  // The ssl state goes first, it does not use the socket any more by then
  EebusSocketDelete(tls->socket);
  tls->socket = NULL;
}

// Maps a failed EebusSocketInterface read or write to the code that mbedTLS expects from its BIO callbacks
static int ToMbedtlsIoError(int socket_err, int would_block_code, int failure_code) {
  switch (socket_err) {
    case kEebusSocketErrorTryAgain: return would_block_code;

    case kEebusSocketErrorConnReset: return MBEDTLS_ERR_NET_CONN_RESET;

    default: return failure_code;
  }
}

// Receive callback of mbedTLS, reads from the socket of the connection
static int BioRecv(void* ctx, unsigned char* buf, size_t len) {
  TlsMbedtls* const tls = (TlsMbedtls*)ctx;

  const int ret = EEBUS_SOCKET_RECV(tls->socket, buf, len);
  return (ret >= 0) ? ret : ToMbedtlsIoError(ret, MBEDTLS_ERR_SSL_WANT_READ, MBEDTLS_ERR_NET_RECV_FAILED);
}

// Send callback of mbedTLS, writes to the socket of the connection
static int BioSend(void* ctx, const unsigned char* buf, size_t len) {
  TlsMbedtls* const tls = (TlsMbedtls*)ctx;

  const int ret = EEBUS_SOCKET_SEND(tls->socket, buf, len);
  return (ret >= 0) ? ret : ToMbedtlsIoError(ret, MBEDTLS_ERR_SSL_WANT_WRITE, MBEDTLS_ERR_NET_SEND_FAILED);
}

static int TlsMbedtlsConfigure(TlsMbedtls* tls, const TlsCertificateObject* tls_cert, bool is_server_role) {
  // The random numbers of the Websocket framing come from the same object, with every mbedTLS version
  TlsRngObject* const rng = TlsMbedtlsRngGet();
  if (rng == NULL) {
    return -1;
  }

  const uint8_t* const cert = (const uint8_t*)TLS_CERTIFICATE_GET_CERTIFICATE(tls_cert);
  const size_t cert_size    = TLS_CERTIFICATE_GET_CERTIFICATE_SIZE(tls_cert);

  int ret = mbedtls_x509_crt_parse_der(&tls->own_cert, cert, cert_size);
  if (ret != 0) {
    return ret;
  }

  const uint8_t* const key = (const uint8_t*)TLS_CERTIFICATE_GET_PRIVATE_KEY(tls_cert);
  const size_t key_size    = TLS_CERTIFICATE_GET_PRIVATE_KEY_SIZE(tls_cert);

  ret = TlsMbedtlsParsePrivateKey(&tls->own_pk, key, key_size, rng);
  if (ret != 0) {
    return ret;
  }

  const int endpoint = is_server_role ? MBEDTLS_SSL_IS_SERVER : MBEDTLS_SSL_IS_CLIENT;

  ret = mbedtls_ssl_config_defaults(&tls->conf, endpoint, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
  if (ret != 0) {
    return ret;
  }

  TlsMbedtlsConfigureCrypto(&tls->conf, rng);

  // SHIP requires ECDHE-ECDSA on secp256r1. Offering only that group keeps the build's other enabled curves
  // (Brainpool-512 for the firmware signature, Curve25519) out of the handshake, where the default group order
  // made the server side pick a slower one: about 0.6 s more on the AT91SAM9261
  static const uint16_t kGroups[] = {MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1, MBEDTLS_SSL_IANA_TLS_GROUP_NONE};
  mbedtls_ssl_conf_groups(&tls->conf, kGroups);

  // SHIP's spec'd TLS profile is TLS 1.2 with ECDHE-ECDSA: allow no other version, as the OpenSSL backend does
  mbedtls_ssl_conf_min_tls_version(&tls->conf, MBEDTLS_SSL_VERSION_TLS1_2);
  mbedtls_ssl_conf_max_tls_version(&tls->conf, MBEDTLS_SSL_VERSION_TLS1_2);

  // SHIP peers are verified by SKI, not by CA chain
  mbedtls_ssl_conf_authmode(&tls->conf, MBEDTLS_SSL_VERIFY_OPTIONAL);

  ret = mbedtls_ssl_conf_own_cert(&tls->conf, &tls->own_cert, &tls->own_pk);
  if (ret != 0) {
    return ret;
  }

  ret = mbedtls_ssl_setup(&tls->ssl, &tls->conf);
  if (ret != 0) {
    return ret;
  }

  mbedtls_ssl_set_bio(&tls->ssl, tls, BioSend, BioRecv, NULL);

  mbedtls_ssl_set_verify(&tls->ssl, PeerCertVerify, tls);

  return 0;
}

// Called by mbedTLS for every certificate of the peer's chain right after it was received, depth 0 is the leaf
static int PeerCertVerify(void* p, mbedtls_x509_crt* crt, int depth, uint32_t* flags) {
  UNUSED(flags);

  TlsMbedtls* const tls = (TlsMbedtls*)p;
  if ((depth != 0) || (tls->peer_cb == NULL)) {
    return 0;
  }

  // A peer whose SKI or fingerprint cannot be told cannot be checked, so it fails the handshake like a refused one
  return (TlsPeerReport(crt->raw.p, crt->raw.len, tls->peer_cb, tls->peer_ctx) != 0) ? MBEDTLS_ERR_X509_FATAL_ERROR : 0;
}

// Runs the handshake to completion on the blocking socket. Returns 0 on success, a negative error code otherwise
static int TlsMbedtlsHandshake(TlsMbedtls* tls, const volatile bool* cancel) {
  int ret;
  while ((ret = mbedtls_ssl_handshake(&tls->ssl)) != 0) {
    if (ret == MBEDTLS_ERR_SSL_CRYPTO_IN_PROGRESS) {
      // A restartable ECC step ran out of its operations budget, a good point to check for an abort
      if ((cancel != NULL) && *cancel) {
        return MBEDTLS_ERR_SSL_CONN_EOF;
      }
      continue;
    }

    if ((ret != MBEDTLS_ERR_SSL_WANT_READ) && (ret != MBEDTLS_ERR_SSL_WANT_WRITE)) {
      return ret;
    }
  }

  return 0;
}

static int Accept(EebusSocketObject* self, EebusSocketObject** client) {
  UNUSED(self);
  UNUSED(client);

  // A TLS connection is never a listening socket
  return kEebusSocketErrorFailed;
}

static int SetNonblock(EebusSocketObject* self) {
  return EEBUS_SOCKET_SET_NONBLOCK(TLS_MBEDTLS(self)->socket);
}

static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us) {
  TlsMbedtls* const tls = TLS_MBEDTLS(self);

  // Data that mbedTLS has decrypted but the caller did not read yet never makes the socket readable
  if (mbedtls_ssl_get_bytes_avail(&tls->ssl) > 0) {
    return 1;
  }

  return EEBUS_SOCKET_WAIT(tls->socket, wait_write, timeout_us);
}

static int Recv(EebusSocketObject* self, uint8_t* buf, size_t len) {
  TlsMbedtls* const tls = TLS_MBEDTLS(self);

  const int ret = mbedtls_ssl_read(&tls->ssl, buf, len);
  if (ret >= 0) {
    return ret;
  }

  switch (ret) {
    case MBEDTLS_ERR_SSL_WANT_READ:
    case MBEDTLS_ERR_SSL_WANT_WRITE: return kEebusSocketErrorTryAgain;

    // The peer closed the connection with close_notify: the same end of the data as a closed socket
    case MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY: return 0;

    case MBEDTLS_ERR_NET_CONN_RESET: return kEebusSocketErrorConnReset;

    default: return kEebusSocketErrorFailed;
  }
}

static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len) {
  TlsMbedtls* const tls = TLS_MBEDTLS(self);

  const int ret = mbedtls_ssl_write(&tls->ssl, buf, len);
  if (ret >= 0) {
    return ret;
  }

  switch (ret) {
    case MBEDTLS_ERR_SSL_WANT_READ:
    case MBEDTLS_ERR_SSL_WANT_WRITE: return kEebusSocketErrorTryAgain;

    case MBEDTLS_ERR_NET_CONN_RESET: return kEebusSocketErrorConnReset;

    default: return kEebusSocketErrorFailed;
  }
}

static void Shutdown(EebusSocketObject* self) {
  EEBUS_SOCKET_SHUTDOWN(TLS_MBEDTLS(self)->socket);
}

static void Close(EebusSocketObject* self) {
  EEBUS_SOCKET_CLOSE(TLS_MBEDTLS(self)->socket);
}

int TlsSha1(const uint8_t* input, size_t input_len, uint8_t output[20]) {
  return TlsMbedtlsSha1(input, input_len, output);
}

int TlsBase64Encode(char* dst, size_t dst_size, size_t* out_len, const uint8_t* src, size_t src_len) {
  return mbedtls_base64_encode((unsigned char*)dst, dst_size, out_len, src, src_len);
}

int TlsRandom(uint8_t* output, size_t output_len) {
  TlsRngObject* const rng = TlsMbedtlsRngGet();
  if (rng == NULL) {
    return -1;
  }

  return TLS_RNG_RANDOM(rng, output, output_len);
}
