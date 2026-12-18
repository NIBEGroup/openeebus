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
 * @brief The source of random bytes that the board has to provide
 */

#ifndef EXAMPLES_FREERTOS_LWIP_PORT_BOARD_RANDOM_H_
#define EXAMPLES_FREERTOS_LWIP_PORT_BOARD_RANDOM_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Fills a buffer with random bytes from the hardware. It has to be a true random number generator (TRNG) or
 *        any other source that an attacker cannot predict. rand() and a counter are not enough: the TLS keys and the
 *        SHIP pairing depend on it. The example has no
 *        implementation that is built: the board support code provides it. board_random.c shows how for
 *        ESP32, STM32 and Atmel SAM.
 * @param[out] buf Receives the random bytes
 * @param len Number of bytes wanted
 * @return 0 on success, otherwise a non-zero value
 */
int BoardRandomFill(unsigned char* buf, size_t len);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // EXAMPLES_FREERTOS_LWIP_PORT_BOARD_RANDOM_H_
