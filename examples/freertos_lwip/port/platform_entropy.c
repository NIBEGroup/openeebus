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
 * @brief The platform hooks that mbedTLS needs on the board, see platform_entropy.h
 */

#include "platform_entropy.h"

#include <stdint.h>

#include <FreeRTOS.h>
#include <mbedtls/entropy.h>
#include <task.h>

#include "board_random.h"

int mbedtls_platform_entropy_source(void* data, unsigned char* output, size_t len, size_t* olen) {
  (void)data;

  if (BoardRandomFill(output, len) != 0) {
    *olen = 0;
    return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
  }

  *olen = len;
  return 0;
}

// MBEDTLS_PLATFORM_MS_TIME_ALT: a monotonic time in milliseconds, which mbedTLS uses for the lifetime of session
// tickets. The tick count of FreeRTOS has 32 bits, so the number of wraps is counted to get 64 bits. It works as long
// as the function is called at least once per wrap of the tick counter (49 days at 1 kHz), which any TLS traffic does.
int64_t mbedtls_ms_time(void) {
  static uint32_t last_ticks = 0;
  static uint32_t wraps      = 0;

  taskENTER_CRITICAL();
  const uint32_t ticks = (uint32_t)xTaskGetTickCount();
  if (ticks < last_ticks) {
    wraps++;
  }

  last_ticks          = ticks;
  const uint32_t high = wraps;
  taskEXIT_CRITICAL();

  const uint64_t total_ticks = ((uint64_t)high << 32) | ticks;
  return (int64_t)((total_ticks * 1000u) / configTICK_RATE_HZ);
}
