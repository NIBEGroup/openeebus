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
 * @brief OpenSSL implementation of the TLS connection, provides TlsConnect(), see tls.h
 *
 * The TLS records go through a BIO that reads and writes the EebusSocketObject of the connection, so OpenSSL does not
 * need to know the descriptor.
 */

#include "src/ship/websocket/native/tls/tls.h"

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/string_util.h"
#include "src/ship/tls_certificate/tls_certificate.h"
#include "src/ship/websocket/native/tls/tls_peer.h"

/** The cipher suites of SHIP, the same as the libwebsockets backend offers */
#define TLS_OPENSSL_CIPHER_LIST "ECDHE-ECDSA-AES128-GCM-SHA256:ECDHE-ECDSA-AES128-CCM8:ECDHE-ECDSA-AES128-SHA256"

/** SHIP requires ECDHE-ECDSA on secp256r1 */
#define TLS_OPENSSL_GROUPS "P-256"

/** The longest time between two checks of the abort flag while the handshake waits for the socket */
#define TLS_OPENSSL_HANDSHAKE_POLL_US 100000u

/**
 * One TLS connection: the socket and the OpenSSL state on top of it. Implements the EebusSocket Interface.
 */
typedef struct TlsOpenssl {
  /** Implements the EebusSocket Interface */
  EebusSocketObject obj;

  EebusSocketObject* socket; /**< Socket the TLS records are sent and received on, owned once TlsConnect() succeeded */
  SSL_CTX* ctx;
  SSL* ssl;
  BIO_METHOD* bio_method; /**< The BIO of ssl is made with it and has to be freed before it */
  TlsPeerCallback peer_cb;
  void* peer_ctx;
} TlsOpenssl;

/**
 * @brief TlsOpenssl pointer typecast
 */
#define TLS_OPENSSL(obj) ((TlsOpenssl*)(obj))

static void Destruct(EebusSocketObject* self);
static int TlsOpensslConfigure(TlsOpenssl* tls, const TlsCertificateObject* tls_cert, bool is_server_role);
static int TlsOpensslHandshake(TlsOpenssl* tls, const volatile bool* cancel);
static int Accept(EebusSocketObject* self, EebusSocketObject** client);
static int SetNonblock(EebusSocketObject* self);
static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us);
static int Recv(EebusSocketObject* self, uint8_t* buf, size_t len);
static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len);
static void Shutdown(EebusSocketObject* self);
static void Close(EebusSocketObject* self);

static const EebusSocketInterface kTlsOpensslMethods = {
    .destruct            = Destruct,
    .socket_accept       = Accept,
    .socket_set_nonblock = SetNonblock,
    .socket_wait         = Wait,
    .socket_recv         = Recv,
    .socket_send         = Send,
    .socket_shutdown     = Shutdown,
    .socket_close        = Close,
};

static EebusError TlsOpensslConstruct(
    TlsOpenssl* self,
    EebusSocketObject* socket,
    const TlsCertificateObject* tls_cert,
    bool is_server_role,
    TlsPeerCallback peer_cb,
    void* peer_ctx
) {
  // Set the "virtual functions table" first, then initialize each member
  EEBUS_SOCKET_INTERFACE(self) = &kTlsOpensslMethods;

  self->socket     = socket;
  self->ctx        = NULL;
  self->ssl        = NULL;
  self->bio_method = NULL;
  self->peer_cb    = peer_cb;
  self->peer_ctx   = peer_ctx;

  return (TlsOpensslConfigure(self, tls_cert, is_server_role) == 0) ? kEebusErrorOk : kEebusErrorInit;
}

EebusSocketObject* TlsConnect(
    EebusSocketObject* socket,
    const TlsCertificateObject* tls_cert,
    bool is_server_role,
    TlsPeerCallback peer_cb,
    void* peer_ctx,
    const volatile bool* cancel
) {
  TlsOpenssl* const tls = (TlsOpenssl*)EEBUS_MALLOC(sizeof(TlsOpenssl));
  if (tls == NULL) {
    return NULL;
  }

  if ((TlsOpensslConstruct(tls, socket, tls_cert, is_server_role, peer_cb, peer_ctx) != kEebusErrorOk)
      || (TlsOpensslHandshake(tls, cancel) != 0)) {
    // The socket stays with the caller
    tls->socket = NULL;
    EebusSocketDelete(EEBUS_SOCKET_OBJECT(tls));
    return NULL;
  }

  return EEBUS_SOCKET_OBJECT(tls);
}

static void Destruct(EebusSocketObject* self) {
  TlsOpenssl* const tls = TLS_OPENSSL(self);

  // Freeing the SSL frees its BIO, which has to go before the method it was made with
  SSL_free(tls->ssl);
  tls->ssl = NULL;

  BIO_meth_free(tls->bio_method);
  tls->bio_method = NULL;

  SSL_CTX_free(tls->ctx);
  tls->ctx = NULL;

  // The SSL state goes first, it does not use the socket any more by then
  EebusSocketDelete(tls->socket);
  tls->socket = NULL;
}

// Read method of the BIO: receives from the socket of the connection
static int BioRead(BIO* bio, char* buf, int len) {
  TlsOpenssl* const tls = (TlsOpenssl*)BIO_get_data(bio);

  BIO_clear_retry_flags(bio);
  if ((buf == NULL) || (len <= 0)) {
    return 0;
  }

  const int ret = EEBUS_SOCKET_RECV(tls->socket, (uint8_t*)buf, (size_t)len);
  if (ret == kEebusSocketErrorTryAgain) {
    BIO_set_retry_read(bio);
  }

  return ret;
}

// Write method of the BIO: sends to the socket of the connection
static int BioWrite(BIO* bio, const char* buf, int len) {
  TlsOpenssl* const tls = (TlsOpenssl*)BIO_get_data(bio);

  BIO_clear_retry_flags(bio);
  if ((buf == NULL) || (len <= 0)) {
    return 0;
  }

  const int ret = EEBUS_SOCKET_SEND(tls->socket, (const uint8_t*)buf, (size_t)len);
  if (ret == kEebusSocketErrorTryAgain) {
    BIO_set_retry_write(bio);
  }

  return ret;
}

// Control method of the BIO: the socket is written without buffering, so a flush has nothing to do
static long BioCtrl(BIO* bio, int cmd, long num, void* ptr) {
  UNUSED(bio);
  UNUSED(num);
  UNUSED(ptr);

  return (cmd == BIO_CTRL_FLUSH) ? 1 : 0;
}

// Makes the BIO that connects the SSL to the socket of the connection
static BIO* BioCreate(TlsOpenssl* tls) {
  tls->bio_method = BIO_meth_new(BIO_TYPE_SOURCE_SINK | BIO_get_new_index(), "eebus socket");
  if (tls->bio_method == NULL) {
    return NULL;
  }

  if ((BIO_meth_set_read(tls->bio_method, BioRead) != 1) || (BIO_meth_set_write(tls->bio_method, BioWrite) != 1)
      || (BIO_meth_set_ctrl(tls->bio_method, BioCtrl) != 1)) {
    return NULL;
  }

  BIO* const bio = BIO_new(tls->bio_method);
  if (bio == NULL) {
    return NULL;
  }

  BIO_set_data(bio, tls);
  BIO_set_init(bio, 1);
  return bio;
}

// Called by OpenSSL for every certificate of the peer's chain, depth 0 is the leaf. SHIP peers are verified by SKI and
// not by a chain of trust, so every certificate is accepted and the leaf is reported to the SKI callback
static int PeerCertVerify(int preverify_ok, X509_STORE_CTX* store_ctx) {
  UNUSED(preverify_ok);

  SSL* const ssl        = (SSL*)X509_STORE_CTX_get_ex_data(store_ctx, SSL_get_ex_data_X509_STORE_CTX_idx());
  TlsOpenssl* const tls = (ssl != NULL) ? (TlsOpenssl*)SSL_get_app_data(ssl) : NULL;
  if ((tls == NULL) || (tls->peer_cb == NULL) || (X509_STORE_CTX_get_error_depth(store_ctx) != 0)) {
    return 1;
  }

  unsigned char* der = NULL;
  const int der_len  = i2d_X509(X509_STORE_CTX_get_current_cert(store_ctx), &der);
  if (der_len <= 0) {
    X509_STORE_CTX_set_error(store_ctx, X509_V_ERR_APPLICATION_VERIFICATION);
    return 0;
  }

  // A peer whose SKI or fingerprint cannot be told cannot be checked, so it fails the handshake like a refused one
  const int ret = TlsPeerReport(der, (size_t)der_len, tls->peer_cb, tls->peer_ctx);
  OPENSSL_free(der);

  if (ret != 0) {
    X509_STORE_CTX_set_error(store_ctx, X509_V_ERR_APPLICATION_VERIFICATION);
    return 0;
  }

  return 1;
}

// Gives the own certificate and private key to the context: with the way that the certificate object offers
static int UseOwnCertificate(SSL_CTX* ctx, const TlsCertificateObject* tls_cert) {
  if (TLS_CERTIFICATE_HAS_SSL_CTX_CONFIG(tls_cert)) {
    return TLS_CERTIFICATE_CONFIGURE_SSL_CTX(tls_cert, ctx);
  }

  const unsigned char* cert = (const unsigned char*)TLS_CERTIFICATE_GET_CERTIFICATE(tls_cert);
  X509* const x509          = d2i_X509(NULL, &cert, (long)TLS_CERTIFICATE_GET_CERTIFICATE_SIZE(tls_cert));
  if (x509 == NULL) {
    return -1;
  }

  const int cert_ret = SSL_CTX_use_certificate(ctx, x509);
  X509_free(x509);
  if (cert_ret != 1) {
    return -1;
  }

  const unsigned char* key = (const unsigned char*)TLS_CERTIFICATE_GET_PRIVATE_KEY(tls_cert);
  EVP_PKEY* const pkey     = d2i_AutoPrivateKey(NULL, &key, (long)TLS_CERTIFICATE_GET_PRIVATE_KEY_SIZE(tls_cert));
  if (pkey == NULL) {
    return -1;
  }

  const int key_ret = SSL_CTX_use_PrivateKey(ctx, pkey);
  EVP_PKEY_free(pkey);

  return ((key_ret == 1) && (SSL_CTX_check_private_key(ctx) == 1)) ? 0 : -1;
}

static int TlsOpensslConfigure(TlsOpenssl* tls, const TlsCertificateObject* tls_cert, bool is_server_role) {
  tls->ctx = SSL_CTX_new(is_server_role ? TLS_server_method() : TLS_client_method());
  if (tls->ctx == NULL) {
    return -1;
  }

  // SHIP's spec'd TLS profile is TLS 1.2 with ECDHE-ECDSA on secp256r1
  if ((SSL_CTX_set_min_proto_version(tls->ctx, TLS1_2_VERSION) != 1)
      || (SSL_CTX_set_max_proto_version(tls->ctx, TLS1_2_VERSION) != 1)
      || (SSL_CTX_set_cipher_list(tls->ctx, TLS_OPENSSL_CIPHER_LIST) != 1)
      || (SSL_CTX_set1_groups_list(tls->ctx, TLS_OPENSSL_GROUPS) != 1)) {
    return -1;
  }

  // A connection is not resumed: SHIP checks the peer's SKI at every connection
  SSL_CTX_set_options(tls->ctx, SSL_OP_NO_TICKET | SSL_OP_NO_COMPRESSION);
  SSL_CTX_set_session_cache_mode(tls->ctx, SSL_SESS_CACHE_OFF);

  if (UseOwnCertificate(tls->ctx, tls_cert) != 0) {
    return -1;
  }

  // The peer's certificate is requested, and accepted whatever it is: PeerCertVerify() hands it to the SKI check
  SSL_CTX_set_verify(tls->ctx, SSL_VERIFY_PEER, PeerCertVerify);

  tls->ssl = SSL_new(tls->ctx);
  if (tls->ssl == NULL) {
    return -1;
  }

  SSL_set_app_data(tls->ssl, tls);

  BIO* const bio = BioCreate(tls);
  if (bio == NULL) {
    return -1;
  }

  // The SSL owns the BIO from here on
  SSL_set_bio(tls->ssl, bio, bio);

  if (is_server_role) {
    SSL_set_accept_state(tls->ssl);
  } else {
    SSL_set_connect_state(tls->ssl);
  }

  return 0;
}

// Runs the handshake to completion on the blocking socket. Returns 0 on success, -1 otherwise
static int TlsOpensslHandshake(TlsOpenssl* tls, const volatile bool* cancel) {
  for (;;) {
    if ((cancel != NULL) && *cancel) {
      return -1;
    }

    ERR_clear_error();
    const int ret = SSL_do_handshake(tls->ssl);
    if (ret == 1) {
      return 0;
    }

    // The socket is blocking, so this is a signal that interrupted a call: wait for the socket and try again
    const int err = SSL_get_error(tls->ssl, ret);
    if ((err != SSL_ERROR_WANT_READ) && (err != SSL_ERROR_WANT_WRITE)) {
      return -1;
    }

    EEBUS_SOCKET_WAIT(tls->socket, err == SSL_ERROR_WANT_WRITE, TLS_OPENSSL_HANDSHAKE_POLL_US);
  }
}

// Maps the result of a failed SSL_read() or SSL_write() to the result of an EebusSocketInterface method
static int ToSocketError(SSL* ssl, int ret) {
  switch (SSL_get_error(ssl, ret)) {
    case SSL_ERROR_WANT_READ:
    case SSL_ERROR_WANT_WRITE: return kEebusSocketErrorTryAgain;

    // The peer closed the connection with close_notify: the same end of the data as a closed socket
    case SSL_ERROR_ZERO_RETURN: return 0;

    default: return kEebusSocketErrorFailed;
  }
}

static int Accept(EebusSocketObject* self, EebusSocketObject** client) {
  UNUSED(self);
  UNUSED(client);

  // A TLS connection is never a listening socket
  return kEebusSocketErrorFailed;
}

static int SetNonblock(EebusSocketObject* self) {
  return EEBUS_SOCKET_SET_NONBLOCK(TLS_OPENSSL(self)->socket);
}

static int Wait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us) {
  TlsOpenssl* const tls = TLS_OPENSSL(self);

  // Data that OpenSSL has decrypted but the caller did not read yet never makes the socket readable
  if (SSL_pending(tls->ssl) > 0) {
    return 1;
  }

  return EEBUS_SOCKET_WAIT(tls->socket, wait_write, timeout_us);
}

static int Recv(EebusSocketObject* self, uint8_t* buf, size_t len) {
  TlsOpenssl* const tls = TLS_OPENSSL(self);

  ERR_clear_error();
  const int ret = SSL_read(tls->ssl, buf, (len > INT_MAX) ? INT_MAX : (int)len);
  return (ret > 0) ? ret : ToSocketError(tls->ssl, ret);
}

static int Send(EebusSocketObject* self, const uint8_t* buf, size_t len) {
  TlsOpenssl* const tls = TLS_OPENSSL(self);

  ERR_clear_error();
  const int ret = SSL_write(tls->ssl, buf, (len > INT_MAX) ? INT_MAX : (int)len);
  return (ret > 0) ? ret : ToSocketError(tls->ssl, ret);
}

static void Shutdown(EebusSocketObject* self) {
  EEBUS_SOCKET_SHUTDOWN(TLS_OPENSSL(self)->socket);
}

static void Close(EebusSocketObject* self) {
  EEBUS_SOCKET_CLOSE(TLS_OPENSSL(self)->socket);
}

int TlsRandom(uint8_t* output, size_t output_len) {
  return (RAND_bytes(output, (int)output_len) == 1) ? 0 : -1;
}

int TlsSha1(const uint8_t* input, size_t input_len, uint8_t output[20]) {
  return (SHA1(input, input_len, output) != NULL) ? 0 : -1;
}

int TlsBase64Encode(char* dst, size_t dst_size, size_t* out_len, const uint8_t* src, size_t src_len) {
  // Four characters for every three bytes, and the NUL that EVP_EncodeBlock() adds
  const size_t needed = ((src_len + 2) / 3) * 4 + 1;
  if ((dst == NULL) || (out_len == NULL) || (dst_size < needed)) {
    return -1;
  }

  *out_len = (size_t)EVP_EncodeBlock((unsigned char*)dst, src, (int)src_len);
  return 0;
}
