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
 * @brief mbedTLS 3.6 configuration for the native Websocket backend of OpenEEBUS on lwIP sockets
 *
 * It is a complete configuration, not a patch of the default one: select it with
 * -DMBEDTLS_CONFIG_FILE=\"mbedtls_user_config.h\" for the mbedTLS library and for the OpenEEBUS sources alike. The
 * two have to see the same options, the layouts of the mbedTLS structures depend on them. The file must not be called
 * mbedtls_config.h: a quoted #include looks next to the including file first, and there it finds the default one.
 *
 * The backend caps TLS at version 1.2 and offers only the curve secp256r1, see tls_mbedtls.c. The configuration keeps
 * ECDHE with ECDSA certificates and, for peers that have RSA certificates, with RSA ones. A device that does not talk
 * to such peers can drop MBEDTLS_RSA_C, MBEDTLS_PKCS1_V15, MBEDTLS_PKCS1_V21, MBEDTLS_X509_RSASSA_PSS_SUPPORT and
 * MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED together with the RSA suites below to save ROM.
 */

#ifndef EXAMPLES_FREERTOS_LWIP_CONFIG_MBEDTLS_USER_CONFIG_H_
#define EXAMPLES_FREERTOS_LWIP_CONFIG_MBEDTLS_USER_CONFIG_H_

// clang-format off

// ---------- Platform ----------

#define MBEDTLS_HAVE_ASM
#define MBEDTLS_PLATFORM_C
// mbedtls_calloc() and mbedtls_free() call calloc() and free(), which port/freertos_heap.c serves from the FreeRTOS
// heap. Without that file, give mbedTLS the FreeRTOS heap with MBEDTLS_PLATFORM_CALLOC_MACRO and
// MBEDTLS_PLATFORM_FREE_MACRO or mbedtls_platform_set_calloc_free(), see "One memory pool" in README.md.
#define MBEDTLS_PLATFORM_MEMORY

// The certificates are checked against the date
#define MBEDTLS_HAVE_TIME
#define MBEDTLS_HAVE_TIME_DATE

// There is no operating system entropy: the example gives mbedtls_platform_entropy_source() to TlsRngMbedtlsCreate(),
// see port/platform_entropy.c
#define MBEDTLS_NO_PLATFORM_ENTROPY

// mbedtls_ms_time() comes from port/platform_entropy.c
#define MBEDTLS_PLATFORM_MS_TIME_ALT

// ---------- Protocol ----------

#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_SRV_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_SSL_ENCRYPT_THEN_MAC
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET

// The backend takes the SKI of the peer in the certificate verify callback, while the handshake runs, and does not call
// mbedtls_ssl_get_peer_cert(). Keep the peer certificate only if your application needs it after the handshake
#define MBEDTLS_SSL_KEEP_PEER_CERTIFICATE

#define MBEDTLS_SSL_ALPN
#define MBEDTLS_SSL_SERVER_NAME_INDICATION

// Smaller TLS buffers, if the peer negotiates it
#define MBEDTLS_SSL_MAX_FRAGMENT_LENGTH

// ECDHE with ECDSA or RSA certificates, GCM first and CBC for the older peers. It only restricts the list, the modules
// that the suites need have to be enabled.
#define MBEDTLS_SSL_CIPHERSUITES                     \
  MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,   \
  MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,   \
  MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,     \
  MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,     \
  MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA256,   \
  MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA384,   \
  MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA256,     \
  MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA384

// ---------- Crypto ----------

#define MBEDTLS_AES_C
#define MBEDTLS_GCM_C
#define MBEDTLS_CCM_C
#define MBEDTLS_CIPHER_C
#define MBEDTLS_CIPHER_MODE_CBC
#define MBEDTLS_CIPHER_MODE_CTR
#define MBEDTLS_CIPHER_PADDING_PKCS7

// SHA-1 for the SKI of a certificate, SHA-256 and SHA-384 for the suites and the signatures
#define MBEDTLS_MD_C
#define MBEDTLS_SHA1_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA384_C

#define MBEDTLS_CTR_DRBG_C
#define MBEDTLS_HMAC_DRBG_C
#define MBEDTLS_ENTROPY_C

#define MBEDTLS_BIGNUM_C
#define MBEDTLS_ECP_C
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED
#define MBEDTLS_ECP_NIST_OPTIM

// The backend splits the elliptic curve computations of the TLS client into steps with mbedtls_ecp_set_max_ops(), so
// another connection can be served in between. Without this option the handshake runs in one step.
#define MBEDTLS_ECP_RESTARTABLE
#define MBEDTLS_ECDH_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_ECDSA_DETERMINISTIC

#define MBEDTLS_RSA_C
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_PKCS1_V21

// Not needed with mbedTLS 3.6 and TLS 1.2, see "What can be sacrificed for ROM" below
#define MBEDTLS_PSA_CRYPTO_C
#define MBEDTLS_PSA_KEY_STORE_DYNAMIC

// ---------- Certificates and keys ----------

#define MBEDTLS_OID_C
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_BASE64_C
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_PK_WRITE_C
#define MBEDTLS_PK_PARSE_EC_EXTENDED
#define MBEDTLS_PK_PARSE_EC_COMPRESSED
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_X509_RSASSA_PSS_SUPPORT

// ---------- Footprint ----------

// No text for the error codes and no mbedtls_x509_crt_info()
#define MBEDTLS_ERROR_STRERROR_DUMMY
#define MBEDTLS_X509_REMOVE_INFO

// ---------- What can be sacrificed for ROM ----------

// Each option below is enabled above and can be switched off when the product does not need it. The sizes are what it
// saved in the firmware image of a heat pump controller (ARM926EJ-S, -Os, mbedTLS 3.6.3 built with -O2), measured
// together with the other options of its group, so they are a guide and not an exact figure. Whenever an option goes,
// remove the ciphersuites and the options that need it too, as the build then fails or the suite is silently unusable.
//
// RSA certificates (about 18 KB): needed only if a peer or a CA chain you talk to uses RSA. EEBUS peers use ECDSA P-256
// certificates, so a device that has no RSA cloud connection can drop the RSA group together with the four
// MBEDTLS_TLS_ECDHE_RSA_* suites in MBEDTLS_SSL_CIPHERSUITES:
//   #undef MBEDTLS_RSA_C
//   #undef MBEDTLS_PKCS1_V15
//   #undef MBEDTLS_PKCS1_V21
//   #undef MBEDTLS_X509_RSASSA_PSS_SUPPORT
//   #undef MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
//
// PSA crypto (the largest part of the 32 KB listed at the end, not measured alone): mbedTLS 3.6 does not need it
// for TLS 1.2 or for this backend. The library code that calls psa_*() is for mbedTLS 4.x only. Do not switch it off
// if you add TLS 1.3 or use the PSA API in your own code:
//   #undef MBEDTLS_PSA_CRYPTO_C
//   #undef MBEDTLS_PSA_KEY_STORE_DYNAMIC
//
// CBC ciphersuites (expected a few KB): drop the four *_CBC_* entries of MBEDTLS_SSL_CIPHERSUITES, and
// MBEDTLS_CIPHER_MODE_CBC and MBEDTLS_CIPHER_PADDING_PKCS7 with them, if all peers negotiate GCM. Not measured on that
// image.
//
// Deterministic ECDSA and HMAC-DRBG (expected a few KB): MBEDTLS_ECDSA_DETERMINISTIC and MBEDTLS_HMAC_DRBG_C. Not
// measured.
//
// SHA-384 (expected a few KB): only the AES-256 suites and SHA-384 signatures need MBEDTLS_SHA384_C. Not measured.
//
// Default configuration: this file already leaves out everything listed here. A configuration that starts from the
// default mbedtls_config.h also has to switch off MBEDTLS_SELF_TEST, MBEDTLS_VERSION_C, MBEDTLS_SSL_RENEGOTIATION, the
// DTLS options and the session cache, cookie and ticket modules, RIPEMD160, the CFB, OFB and XTS modes, the PSK and RSA
// key exchanges, the unused curves and the CRL, CSR and certificate writing modules. Together they saved about 32 KB.

// clang-format on

#endif  // EXAMPLES_FREERTOS_LWIP_CONFIG_MBEDTLS_USER_CONFIG_H_
