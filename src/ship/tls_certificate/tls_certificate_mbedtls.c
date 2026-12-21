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
 * @brief Tls Certificate mbedTLS based implementation
 */

#include <mbedtls/platform_util.h>
#include <mbedtls/version.h>
#include <mbedtls/x509.h>
#include <mbedtls/x509_crt.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#if MBEDTLS_VERSION_MAJOR >= 4
#include <psa/crypto.h>
#else
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/md.h>
#include <mbedtls/sha1.h>
#include <mbedtls/sha256.h>
#endif

#include "src/common/array_util.h"
#include "src/common/debug.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/string_util.h"
#include "src/ship/tls_certificate/tls_certificate.h"

/** Set TLS_CERTIFICATE_MBEDTLS_DEBUG 1 to enable debug prints */
#ifndef TLS_CERTIFICATE_MBEDTLS_DEBUG
#define TLS_CERTIFICATE_MBEDTLS_DEBUG 0
#endif

/** Tls Certificate mbedTLS debug printf(), enabled whith TLS_CERTIFICATE_MBEDTLS_DEBUG = 1 */
#if TLS_CERTIFICATE_MBEDTLS_DEBUG
#define TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF(fmt, ...) DebugPrintf(fmt, ##__VA_ARGS__)
#else
#define TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF(fmt, ...)
#endif  // TLS_CERTIFICATE_MBEDTLS_DEBUG

#define PKEY_BUF_SIZE 2048

typedef struct TlsCertificate TlsCertificate;

struct TlsCertificate {
  /** Implements the Tls Certificate Interface */
  TlsCertificateObject obj;

  const uint8_t* cert;
  int32_t cert_size;

  const uint8_t* pkey;
  int32_t pkey_size;

  const char* ski;
};

#define TLS_CERTIFICATE(obj) ((TlsCertificate*)(obj))

static void Destruct(TlsCertificateObject* self);
static const char* GetSki(const TlsCertificateObject* self);
static const void* GetCertificate(const TlsCertificateObject* self);
static size_t GetCertificateSize(const TlsCertificateObject* self);
static const void* GetPrivateKey(const TlsCertificateObject* self);
static size_t GetPrivateKeySize(const TlsCertificateObject* self);

static const TlsCertificateInterface tls_certificate_methods = {
    .destruct             = Destruct,
    .get_ski              = GetSki,
    .get_certificate      = GetCertificate,
    .get_certificate_size = GetCertificateSize,
    .get_private_key      = GetPrivateKey,
    .get_private_key_size = GetPrivateKeySize,
};

static void TlsCertificateConstruct(TlsCertificate* self);
static const char* CalcSubjectKeyIdStringWithBuf(const mbedtls_x509_crt* cert, unsigned char* buf, size_t buf_size);
static const char* CalcSubjectKeyIdString(const mbedtls_x509_crt* cert);
static bool CheckSki(const mbedtls_x509_crt* cert, const char* ski);
static EebusError ParseX509Certificate(TlsCertificate* self, const char* cert_buf, size_t cert_buf_size);
static EebusError ParseX509PrivateKey(TlsCertificate* self, const char* key_buf, size_t key_buf_size);

static bool CryptoInit(void) {
#if MBEDTLS_VERSION_MAJOR >= 4
  // PSA initialization is idempotent and is also required before parsing keys.
  return psa_crypto_init() == PSA_SUCCESS;
#else
  return true;
#endif
}

void TlsCertificateConstruct(TlsCertificate* self) {
  // Override "virtual functions table"
  TLS_CERTIFICATE_INTERFACE(self) = &tls_certificate_methods;

  self->cert      = NULL;
  self->cert_size = 0;
  self->pkey      = NULL;
  self->pkey_size = 0;
  self->ski       = NULL;
}

const char* CalcSubjectKeyIdStringWithBuf(const mbedtls_x509_crt* cert, unsigned char* buf, size_t buf_size) {
  const mbedtls_pk_context* const pk = &cert->pk;

  int len = mbedtls_pk_write_pubkey_der(pk, buf, buf_size);
  if (len < 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_pk_write_pubkey_der failed: -0x%04X\n", -len);
    return NULL;
  }

  // Since mbedtls_pk_write_pubkey_der writes data at the end of the buffer
  unsigned char* p = buf + buf_size - len;

  // Verify and skip the outer SEQUENCE
  if ((len < 4) || (p[0] != 0x30)) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Invalid outer ASN.1 sequence\n");
    return NULL;
  }

  // Skip the outer sequence header
  int header_size = 2;
  if (p[1] & 0x80) {
    header_size = 2 + (p[1] & 0x7F);
  }

  p += header_size;
  len -= header_size;

  // Skip the AlgorithmIdentifier sequence
  if ((len < 2) || (p[0] != 0x30)) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Invalid AlgorithmIdentifier sequence\n");
    return NULL;
  }

  int alg_len = p[1] + 2;  // Include sequence header
  p += alg_len;
  len -= alg_len;

  // Skip the BIT STRING tag and length
  if ((len < 2) || (p[0] != 0x03)) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Invalid BIT STRING tag\n");
    return NULL;
  }

  header_size = 2;
  if (p[1] & 0x80) {
    header_size = 2 + (p[1] & 0x7F);
  }

  p += header_size;
  len -= header_size;

  // Skip unused bits byte
  p += 1;
  len -= 1;

  // Calculate SHA1 hash of the remaining raw key data
  unsigned char sha1[20];
#if MBEDTLS_VERSION_MAJOR >= 4
  // mbedTLS 4.x removed the legacy hash API, use PSA
  size_t sha1_len = 0;
  int ret         = (int)psa_hash_compute(PSA_ALG_SHA_1, p, len, sha1, sizeof(sha1), &sha1_len);
#else
  int ret = mbedtls_sha1(p, len, sha1);
#endif
  if (ret != 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_sha1 failed: -0x%04X\n", -ret);
    return NULL;
  }

  return StringWithHex(sha1, sizeof(sha1));
}

const char* CalcSubjectKeyIdString(const mbedtls_x509_crt* cert) {
  static const size_t kBufSize = 2048;

  unsigned char* buf = EEBUS_MALLOC(kBufSize);
  if (buf == NULL) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Failed to allocate memory for Subject Key Identifier buffer\n");
    return NULL;
  }

  const char* const ski = CalcSubjectKeyIdStringWithBuf(cert, buf, kBufSize);
  EEBUS_FREE(buf);
  return ski;
}

bool CheckSki(const mbedtls_x509_crt* cert, const char* ski) {
  if ((cert == NULL) || (ski == NULL)) {
    return false;
  }

  if ((cert->subject_key_id.p == NULL) || (cert->subject_key_id.len == 0)) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Subject Key Identifier is empty\n");
    return false;
  }

  const char* const ski_stored = StringWithHex(cert->subject_key_id.p, cert->subject_key_id.len);
  if (ski_stored == NULL) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Failed to allocate memory for stored Subject Key Identifier\n");
    return false;
  }

  const bool ok = !strcmp(ski, ski_stored);
  StringDelete((char*)ski_stored);
  return ok;
}

EebusError ParseX509Certificate(TlsCertificate* self, const char* cert_buf, size_t cert_buf_size) {
  if (!CryptoInit()) {
    return kEebusErrorInit;
  }

  char* pem_buf = EEBUS_MALLOC(cert_buf_size + 1);
  if (pem_buf == NULL) {
    return kEebusErrorMemory;
  }

  memcpy(pem_buf, cert_buf, cert_buf_size);
  pem_buf[cert_buf_size] = '\0';  // Null-terminate

  mbedtls_x509_crt cert;
  mbedtls_x509_crt_init(&cert);
  int ret = mbedtls_x509_crt_parse(&cert, (void*)pem_buf, cert_buf_size + 1);
  EEBUS_FREE(pem_buf);
  if (ret != 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_x509_crt_parse failed: -0x%04X\n", -ret);
    return kEebusErrorInit;
  }

  // DER data is available in cert.raw.p and cert.raw.len
  self->cert      = ArrayCopy(cert.raw.p, cert.raw.len, sizeof(uint8_t));
  self->cert_size = cert.raw.len;
  if (self->cert == NULL) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Failed to allocate memory for certificate\n");
    mbedtls_x509_crt_free(&cert);
    return kEebusErrorMemoryAllocate;
  }

  self->ski     = CalcSubjectKeyIdString(&cert);
  const bool ok = CheckSki(&cert, self->ski);
  if (!ok) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Invalid Subject Key Identifier\n");
  }

  mbedtls_x509_crt_free(&cert);
  return ok ? kEebusErrorOk : kEebusErrorInit;
}

/**
 * @brief Converts a PEM private key to DER.
 * @param pem_buf Null-terminated PEM private key
 * @param pem_buf_size Size of the PEM data including the terminating null
 * @param[out] der_buf Buffer that receives the DER data at its end
 * @param der_buf_size Size of the DER buffer
 * @return Size of the DER data, or 0 on failure
 */
static int32_t PemPrivateKeyToDer(const char* pem_buf, size_t pem_buf_size, uint8_t* der_buf, size_t der_buf_size) {
  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);

#if MBEDTLS_VERSION_MAJOR >= 4
  // mbedTLS 4.x dropped the RNG arguments (PSA provides RNG)
  int ret = mbedtls_pk_parse_key(&pk, (const unsigned char*)pem_buf, pem_buf_size, NULL, 0);
#else
  int ret = mbedtls_pk_parse_key(&pk, (const unsigned char*)pem_buf, pem_buf_size, NULL, 0, NULL, NULL);
#endif
  if (ret != 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_pk_parse_key failed: -0x%04X\n", -ret);
    mbedtls_pk_free(&pk);
    return 0;
  }

  ret = mbedtls_pk_write_key_der(&pk, der_buf, der_buf_size);
  if (ret <= 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_pk_write_key_der failed\n");
  }

  // The parsed key is not needed any more: only its DER copy is kept
  mbedtls_pk_free(&pk);
  return (ret > 0) ? ret : 0;
}

EebusError ParseX509PrivateKey(TlsCertificate* self, const char* key_buf, size_t key_buf_size) {
  if (!CryptoInit()) {
    return kEebusErrorInit;
  }

  char* pem_buf = EEBUS_MALLOC(key_buf_size + 1);
  if (pem_buf == NULL) {
    return kEebusErrorMemory;
  }

  memcpy(pem_buf, key_buf, key_buf_size);
  pem_buf[key_buf_size] = '\0';  // Null-terminate

  uint8_t* pkey_buf = EEBUS_MALLOC(PKEY_BUF_SIZE);
  if (pkey_buf == NULL) {
    EEBUS_FREE(pem_buf);
    return kEebusErrorMemoryAllocate;
  }

  memset(pkey_buf, 0, PKEY_BUF_SIZE);
  const int32_t pkey_size = PemPrivateKeyToDer(pem_buf, key_buf_size + 1, pkey_buf, PKEY_BUF_SIZE);
  EEBUS_FREE(pem_buf);
  if (pkey_size == 0) {
    EEBUS_FREE(pkey_buf);
    return kEebusErrorInit;
  }

  self->pkey_size = pkey_size;
  self->pkey      = ArrayCopy(pkey_buf + (PKEY_BUF_SIZE - pkey_size), pkey_size, sizeof(uint8_t));
  EEBUS_FREE(pkey_buf);
  if (self->pkey == NULL) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("Failed to allocate memory for private key\n");
    return kEebusErrorMemoryAllocate;
  }

  return kEebusErrorOk;
}

TlsCertificateObject* TlsCertificateLoadX509KeyPair(const char* cert_file, const char* key_file) {
  UNUSED(cert_file);
  UNUSED(key_file);

  return NULL;  // Not implemented
}

TlsCertificateObject*
TlsCertificateParseX509KeyPair(const char* cert_buf, size_t cert_buf_size, const char* key_buf, size_t key_buf_size) {
  TlsCertificate* const tls_certificate = (TlsCertificate*)EEBUS_MALLOC(sizeof(TlsCertificate));
  if (tls_certificate == NULL) {
    return NULL;
  }

  TlsCertificateConstruct(tls_certificate);

  if ((ParseX509Certificate(tls_certificate, cert_buf, cert_buf_size) != kEebusErrorOk)
      || (ParseX509PrivateKey(tls_certificate, key_buf, key_buf_size) != kEebusErrorOk)) {
    TlsCertificateDelete(TLS_CERTIFICATE_OBJECT(tls_certificate));
    return NULL;
  }

  return TLS_CERTIFICATE_OBJECT(tls_certificate);
}

void Destruct(TlsCertificateObject* self) {
  TlsCertificate* const tls_cert = TLS_CERTIFICATE(self);

  if (tls_cert->pkey != NULL) {
    if (tls_cert->pkey_size > 0) {
      mbedtls_platform_zeroize((uint8_t*)tls_cert->pkey, tls_cert->pkey_size);
    }

    EEBUS_FREE((uint8_t*)tls_cert->pkey);
    tls_cert->pkey = NULL;
  }

  if (tls_cert->cert != NULL) {
    if (tls_cert->cert_size > 0) {
      mbedtls_platform_zeroize((uint8_t*)tls_cert->cert, tls_cert->cert_size);
    }

    EEBUS_FREE((uint8_t*)tls_cert->cert);
    tls_cert->cert = NULL;
  }

  StringDelete((char*)tls_cert->ski);
  tls_cert->ski = NULL;
}

const char* GetSki(const TlsCertificateObject* self) {
  return TLS_CERTIFICATE(self)->ski;
}

const void* GetCertificate(const TlsCertificateObject* self) {
  return TLS_CERTIFICATE(self)->cert;
}

size_t GetCertificateSize(const TlsCertificateObject* self) {
  return TLS_CERTIFICATE(self)->cert_size;
}

const void* GetPrivateKey(const TlsCertificateObject* self) {
  return TLS_CERTIFICATE(self)->pkey;
}

size_t GetPrivateKeySize(const TlsCertificateObject* self) {
  return TLS_CERTIFICATE(self)->pkey_size;
}

const char* TlsCertificateCalcPublicKeySki(const uint8_t* cert, size_t cert_size) {
  if ((cert == NULL) || (cert_size == 0)) {
    return NULL;
  }

  if (!CryptoInit()) {
    return NULL;
  }

  const unsigned char* p = cert;
  mbedtls_x509_crt x509_cert;
  mbedtls_x509_crt_init(&x509_cert);
  int ret = mbedtls_x509_crt_parse_der(&x509_cert, p, cert_size);
  if (ret != 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_x509_crt_parse_der failed: -0x%04X\n", -ret);
    return NULL;
  }

  const char* const ski = CalcSubjectKeyIdString(&x509_cert);
  mbedtls_x509_crt_free(&x509_cert);
  return ski;
}

const char* TlsCertificateCalcFingerprintSha256(const uint8_t* cert, size_t cert_size) {
  if ((cert == NULL) || (cert_size == 0)) {
    return NULL;
  }

  if (!CryptoInit()) {
    return NULL;
  }

  mbedtls_x509_crt x509_cert;
  mbedtls_x509_crt_init(&x509_cert);

  int ret = mbedtls_x509_crt_parse_der(&x509_cert, cert, cert_size);
  if (ret != 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_x509_crt_parse_der failed: -0x%04X\n", -ret);
    mbedtls_x509_crt_free(&x509_cert);
    return NULL;
  }

  // raw is the certificate's own DER encoding, which is what a fingerprint is
  // defined over (SHIP Pairing Service TS 1.0.0, section 6.2). Hashing it rather
  // than the caller's buffer keeps the result correct if the buffer holds more
  // than the certificate.
  uint8_t sha256[TLS_CERTIFICATE_SHA256_SIZE];
#if MBEDTLS_VERSION_MAJOR >= 4
  size_t hash_size = 0;
  ret = (int)psa_hash_compute(PSA_ALG_SHA_256, x509_cert.raw.p, x509_cert.raw.len, sha256, sizeof(sha256), &hash_size);
  if ((ret == PSA_SUCCESS) && (hash_size != sizeof(sha256))) {
    ret = PSA_ERROR_GENERIC_ERROR;
  }
#else
  ret = mbedtls_sha256(x509_cert.raw.p, x509_cert.raw.len, sha256, 0);
#endif
  mbedtls_x509_crt_free(&x509_cert);

  if (ret != 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("SHA-256 failed: -0x%04X\n", -ret);
    return NULL;
  }

  return StringWithHexUpper(sha256, sizeof(sha256));
}

const char* TlsCertificateGetCurveName(const uint8_t* cert, size_t cert_size) {
  if ((cert == NULL) || (cert_size == 0)) {
    return NULL;
  }

  if (!CryptoInit()) {
    return NULL;
  }

  mbedtls_x509_crt x509_cert;
  mbedtls_x509_crt_init(&x509_cert);

  const int ret = mbedtls_x509_crt_parse_der(&x509_cert, cert, cert_size);
  if (ret != 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_x509_crt_parse_der failed: -0x%04X\n", -ret);
    mbedtls_x509_crt_free(&x509_cert);
    return NULL;
  }

#if MBEDTLS_VERSION_MAJOR >= 4
  psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
  const int attributes_ret      = mbedtls_pk_get_psa_attributes(&x509_cert.pk, PSA_KEY_USAGE_VERIFY_HASH, &attributes);
  const psa_key_type_t key_type = psa_get_key_type(&attributes);
  const size_t key_bits         = psa_get_key_bits(&attributes);
  psa_reset_key_attributes(&attributes);
  mbedtls_x509_crt_free(&x509_cert);

  if ((attributes_ret != 0) || !PSA_KEY_TYPE_IS_ECC(key_type)) {
    return NULL;
  }

  const psa_ecc_family_t family = PSA_KEY_TYPE_ECC_GET_FAMILY(key_type);
  if ((family == PSA_ECC_FAMILY_SECP_R1) && (key_bits == 256)) {
    return TLS_CERTIFICATE_CURVE_SECP256R1;
  }

  if (family == PSA_ECC_FAMILY_BRAINPOOL_P_R1) {
    switch (key_bits) {
      case 256: return TLS_CERTIFICATE_CURVE_BRAINPOOLP256R1;
      case 384: return TLS_CERTIFICATE_CURVE_BRAINPOOLP384R1;
      default: return NULL;
    }
  }

  return NULL;
#else
  if (!mbedtls_pk_can_do(&x509_cert.pk, MBEDTLS_PK_ECKEY)) {
    mbedtls_x509_crt_free(&x509_cert);
    return NULL;
  }

  // The group id is mapped onto the spelling the EEBUS specifications use rather
  // than being reported as mbedTLS names it.
  const mbedtls_ecp_group_id grp_id = mbedtls_ecp_keypair_get_group_id(mbedtls_pk_ec(x509_cert.pk));
  mbedtls_x509_crt_free(&x509_cert);

  switch (grp_id) {
    case MBEDTLS_ECP_DP_SECP256R1: return TLS_CERTIFICATE_CURVE_SECP256R1;
    case MBEDTLS_ECP_DP_BP256R1: return TLS_CERTIFICATE_CURVE_BRAINPOOLP256R1;
    case MBEDTLS_ECP_DP_BP384R1: return TLS_CERTIFICATE_CURVE_BRAINPOOLP384R1;
    default: return NULL;
  }
#endif
}

EebusError TlsCertificateRandomBytes(uint8_t* buf, size_t buf_size) {
  if (buf == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  if (buf_size == 0) {
    return kEebusErrorInputArgumentOutOfRange;
  }

#if MBEDTLS_VERSION_MAJOR >= 4
  if (!CryptoInit()) {
    return kEebusErrorNotAvailable;
  }

  return (psa_generate_random(buf, buf_size) == PSA_SUCCESS) ? kEebusErrorOk : kEebusErrorOther;
#else
  // Seeded per call rather than kept as a shared generator: this is called for
  // one-off values only, and a file scope generator would need the locking that
  // the library deliberately leaves to its platform backends.
  //
  // Seeding fails when the mbedTLS entropy pool has no source, which is the
  // default on a bare metal target (MBEDTLS_NO_PLATFORM_ENTROPY without
  // MBEDTLS_ENTROPY_HARDWARE_ALT). The integrator must register one with
  // mbedtls_entropy_add_source(). Failing is deliberate: predictable octets here
  // would defeat the values this exists to produce.
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context ctr_drbg;
  mbedtls_entropy_init(&entropy);
  mbedtls_ctr_drbg_init(&ctr_drbg);

  EebusError error = kEebusErrorOk;

  int ret = mbedtls_ctr_drbg_seed(&ctr_drbg, mbedtls_entropy_func, &entropy, NULL, 0);
  if (ret != 0) {
    TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_ctr_drbg_seed failed: -0x%04X\n", -ret);
    error = kEebusErrorNotAvailable;
  } else {
    ret = mbedtls_ctr_drbg_random(&ctr_drbg, buf, buf_size);
    if (ret != 0) {
      TLS_CERTIFICATE_MBEDTLS_DEBUG_PRINTF("mbedtls_ctr_drbg_random failed: -0x%04X\n", -ret);
      error = kEebusErrorOther;
    }
  }

  mbedtls_ctr_drbg_free(&ctr_drbg);
  mbedtls_entropy_free(&entropy);

  return error;
#endif
}

EebusError
TlsCertificateHmacSha256(const uint8_t* key, size_t key_size, const uint8_t* msg, size_t msg_size, uint8_t* digest) {
  if ((key == NULL) || (msg == NULL) || (digest == NULL)) {
    return kEebusErrorInputArgumentNull;
  }

  if (key_size == 0) {
    return kEebusErrorInputArgumentOutOfRange;
  }

#if MBEDTLS_VERSION_MAJOR >= 4
  if (!CryptoInit()) {
    return kEebusErrorInit;
  }

  psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
  mbedtls_svc_key_id_t key_id     = MBEDTLS_SVC_KEY_ID_INIT;
  psa_set_key_type(&attributes, PSA_KEY_TYPE_HMAC);
  psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_MESSAGE);
  psa_set_key_algorithm(&attributes, PSA_ALG_HMAC(PSA_ALG_SHA_256));

  psa_status_t status = psa_import_key(&attributes, key, key_size, &key_id);
  psa_reset_key_attributes(&attributes);
  if (status != PSA_SUCCESS) {
    return (status == PSA_ERROR_NOT_SUPPORTED) ? kEebusErrorNotSupported : kEebusErrorOther;
  }

  size_t digest_size = 0;
  status             = psa_mac_compute(
      key_id,
      PSA_ALG_HMAC(PSA_ALG_SHA_256),
      msg,
      msg_size,
      digest,
      TLS_CERTIFICATE_SHA256_SIZE,
      &digest_size
  );
  const psa_status_t cleanup_status = psa_destroy_key(key_id);
  if ((cleanup_status != PSA_SUCCESS) || ((status == PSA_SUCCESS) && (digest_size != TLS_CERTIFICATE_SHA256_SIZE))) {
    return kEebusErrorOther;
  }

  if (status != PSA_SUCCESS) {
    return (status == PSA_ERROR_NOT_SUPPORTED) ? kEebusErrorNotSupported : kEebusErrorOther;
  }
#else
  const mbedtls_md_info_t* const md_info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (md_info == NULL) {
    return kEebusErrorNotSupported;
  }

  if (mbedtls_md_hmac(md_info, key, key_size, msg, msg_size, digest) != 0) {
    return kEebusErrorOther;
  }
#endif

  return kEebusErrorOk;
}
