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
 * @brief Ship Pairing Ring Buffer implementation declarations
 */

#ifndef SRC_SHIP_SHIP_PAIRING_SHIP_PAIRING_RING_BUFFER_H_
#define SRC_SHIP_SHIP_PAIRING_SHIP_PAIRING_RING_BUFFER_H_

#include <stddef.h>

#include "src/common/eebus_malloc.h"
#include "src/ship/api/ship_pairing_ring_buffer_interface.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

ShipPairingRingBufferObject* ShipPairingRingBufferCreate(void);

static inline void ShipPairingRingBufferDelete(ShipPairingRingBufferObject* ship_pairing_ring_buffer) {
  if (ship_pairing_ring_buffer != NULL) {
    SHIP_PAIRING_RING_BUFFER_DESTRUCT(ship_pairing_ring_buffer);
    EEBUS_FREE(ship_pairing_ring_buffer);
  }
}

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SHIP_SHIP_PAIRING_SHIP_PAIRING_RING_BUFFER_H_
