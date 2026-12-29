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
 * @brief FreeRTOS include-path portability shim.
 *
 * ESP-IDF vendors FreeRTOS under a "freertos/" directory prefix
 * (<freertos/FreeRTOS.h>, ...) and defines ESP_PLATFORM automatically for
 * every ESP-IDF build - no consumer configuration needed. Other FreeRTOS
 * ports/distributions (e.g. the vanilla FreeRTOS sources vendored by
 * STM32CubeF7) expose the same headers at the plain, unprefixed path
 * instead. This header (and its queue.h/semphr.h/task.h/timers.h siblings)
 * is the single place that knows about that difference, so the rest of
 * this library can just write #include "src/common/freertos/freertos.h"
 * regardless of target.
 */

#ifndef SRC_COMMON_FREERTOS_FREERTOS_H_
#define SRC_COMMON_FREERTOS_FREERTOS_H_

#ifdef ESP_PLATFORM
#include <freertos/FreeRTOS.h>
#else
#include <FreeRTOS.h>
#endif

#endif  // SRC_COMMON_FREERTOS_FREERTOS_H_
