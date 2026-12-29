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
 * @brief The entropy source of the board for mbedTLS, implemented in platform_entropy.c
 */

#ifndef EXAMPLES_FREERTOS_LWIP_PORT_PLATFORM_ENTROPY_H_
#define EXAMPLES_FREERTOS_LWIP_PORT_PLATFORM_ENTROPY_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Entropy source for TlsRngMbedtlsCreate(), as MBEDTLS_NO_PLATFORM_ENTROPY is set
 * @param data Not used
 * @param[out] output Receives the random bytes
 * @param len Number of bytes wanted
 * @param[out] olen Receives the number of bytes written, @p len on success
 * @return 0 on success, otherwise MBEDTLS_ERR_ENTROPY_SOURCE_FAILED
 */
int mbedtls_platform_entropy_source(void* data, unsigned char* output, size_t len, size_t* olen);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // EXAMPLES_FREERTOS_LWIP_PORT_PLATFORM_ENTROPY_H_
