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
 * @brief Random number source interface of the native Websocket
 *
 * The TLS code and the Websocket framing draw their random bytes from one TlsRngObject, so the generator and its
 * entropy source can be chosen by the application, see TlsMbedtlsRngInit().
 */

#ifndef SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_RNG_INTERFACE_H_
#define SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_RNG_INTERFACE_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief TLS RNG Interface ("virtual functions table" declaration)
 */
typedef struct TlsRngInterface TlsRngInterface;

/**
 * @brief TLS RNG Object type definition ("abstract class", has no members but only a pointer to the "virtual
 * functions table")
 */
typedef struct TlsRngObject TlsRngObject;

/**
 * @brief TLS RNG Interface Structure
 */
struct TlsRngInterface {
  /** Releases the generator. Does not free the object, see TlsRngMbedtlsDelete(). */
  void (*destruct)(TlsRngObject* self);

  /**
   * Fills @p output with @p output_len random bytes. It is called from several threads at once, so it has to be
   * thread-safe. Returns 0 on success, non-zero on failure.
   */
  int (*random)(TlsRngObject* self, uint8_t* output, size_t output_len);
};

/**
 * @brief TLS RNG Object Structure
 */
struct TlsRngObject {
  const TlsRngInterface* interface_;
};

/**
 * @brief TLS RNG pointer typecast
 */
#define TLS_RNG_OBJECT(obj) ((TlsRngObject*)(obj))

/**
 * @brief TLS RNG Interface class pointer typecast
 */
#define TLS_RNG_INTERFACE(obj) (TLS_RNG_OBJECT(obj)->interface_)

/**
 * @brief TLS RNG Destruct caller definition
 */
#define TLS_RNG_DESTRUCT(obj) (TLS_RNG_INTERFACE(obj)->destruct(obj))

/**
 * @brief TLS RNG Random caller definition
 */
#define TLS_RNG_RANDOM(obj, output, output_len) (TLS_RNG_INTERFACE(obj)->random(obj, output, output_len))

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_WEBSOCKET_NATIVE_TLS_MBEDTLS_TLS_RNG_INTERFACE_H_
