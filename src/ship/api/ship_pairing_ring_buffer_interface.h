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
 * @brief Ship Pairing Ring Buffer interface declarations
 */

#ifndef SRC_SHIP_API_SHIP_PAIRING_RING_BUFFER_INTERFACE_H_
#define SRC_SHIP_API_SHIP_PAIRING_RING_BUFFER_INTERFACE_H_

#include "src/ship/api/ship_pairing_entry.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Entries the ring buffer holds
 *
 * Section 11.2 requires at least ten. More would only make a replay that is
 * already implausible marginally harder, so ten it is.
 */
#define SHIP_PAIRING_RING_BUFFER_SIZE 10

/** @brief Longest algorithm identifier the ring buffer stores, with terminator */
#define SHIP_PAIRING_ALG_BUF_SIZE 16

/** @brief A digest as 64 hexadecimal digits, with terminator */
#define SHIP_PAIRING_DIGEST_BUF_SIZE ((SHIP_PAIRING_DIGEST_SIZE * 2) + 1)

/**
 * @brief One entry of the ring buffer
 *
 * An entry is unset when its digest is empty. Only the algorithm and the digest
 * are stored: section 10.4 is explicit that the ring buffer is not a trust
 * store and exists solely to recognise a request that has been seen before.
 */
typedef struct {
  char alg[SHIP_PAIRING_ALG_BUF_SIZE];
  char digest[SHIP_PAIRING_DIGEST_BUF_SIZE];
} ShipPairingRingEntry;

/**
 * @brief The ring buffer and its index, as they are persisted
 *
 * Section 11.2 requires both to be stored persistently. Nothing in this library
 * writes to a file system, so the integrator loads this at start up and saves
 * it whenever it changes, the same way it owns the SKI and SHIP ID of a
 * ServiceDetails. It holds no secret: the secret that verified a digest is not
 * part of it.
 *
 * The layout is plain characters and one octet, so it can be written to storage
 * and read back on any target without conversion.
 */
typedef struct {
  ShipPairingRingEntry entries[SHIP_PAIRING_RING_BUFFER_SIZE];

  /**
   * @brief Index the next accepted request is stored at, counting from 1
   *
   * Numbered as section 11.2 numbers it, so that the code can be read against
   * the specification. Zero means the buffer has never been written.
   */
  uint8_t next;
} ShipPairingRingBuffer;

/**
 * @brief Ship Pairing Ring Buffer Interface
 * (Ship Pairing Ring Buffer "virtual functions table" declaration)
 */
typedef struct ShipPairingRingBufferInterface ShipPairingRingBufferInterface;

/**
 * @brief Ship Pairing Ring Buffer Object type definition
 * ("abstract class", has no members but only pointer to
 * "virtual functions table")
 */
typedef struct ShipPairingRingBufferObject ShipPairingRingBufferObject;

/**
 * @brief ShipPairingRingBuffer Interface Structure
 */
struct ShipPairingRingBufferInterface {
  void (*destruct)(ShipPairingRingBufferObject* self);
  bool (*contains)(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry);
  void (*add)(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry);
  bool (*has_current_entry)(const ShipPairingRingBufferObject* self);
  void (*copy_to)(const ShipPairingRingBufferObject* self, ShipPairingRingBuffer* destination);
  bool (*copy_from)(ShipPairingRingBufferObject* self, const ShipPairingRingBuffer* source);
};

/**
 * @brief Ship Pairing Ring Buffer Object Structure
 */
struct ShipPairingRingBufferObject {
  const ShipPairingRingBufferInterface* interface;
};

/**
 * @brief Ship Pairing Ring Buffer pointer typecast
 */
#define SHIP_PAIRING_RING_BUFFER_OBJECT(obj) ((ShipPairingRingBufferObject*)(obj))

/**
 * @brief Ship Pairing Ring Buffer Interface class pointer typecast
 */
#define SHIP_PAIRING_RING_BUFFER_INTERFACE(obj) (SHIP_PAIRING_RING_BUFFER_OBJECT(obj)->interface)

/**
 * @brief Ship Pairing Ring Buffer Destruct caller definition
 */
#define SHIP_PAIRING_RING_BUFFER_DESTRUCT(obj) (SHIP_PAIRING_RING_BUFFER_INTERFACE(obj)->destruct(obj))

/**
 * @brief Ship Pairing Ring Buffer Contains caller definition
 */
#define SHIP_PAIRING_RING_BUFFER_CONTAINS(obj, entry) (SHIP_PAIRING_RING_BUFFER_INTERFACE(obj)->contains(obj, entry))

/**
 * @brief Ship Pairing Ring Buffer Add caller definition
 */
#define SHIP_PAIRING_RING_BUFFER_ADD(obj, entry) (SHIP_PAIRING_RING_BUFFER_INTERFACE(obj)->add(obj, entry))

#define SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(obj) \
  (SHIP_PAIRING_RING_BUFFER_INTERFACE(obj)->has_current_entry(obj))

/**
 * @brief Ship Pairing Ring Buffer Copy To caller definition
 */
#define SHIP_PAIRING_RING_BUFFER_COPY_TO(obj, destination) \
  (SHIP_PAIRING_RING_BUFFER_INTERFACE(obj)->copy_to(obj, destination))

/**
 * @brief Ship Pairing Ring Buffer Copy From caller definition
 */
#define SHIP_PAIRING_RING_BUFFER_COPY_FROM(obj, source) \
  (SHIP_PAIRING_RING_BUFFER_INTERFACE(obj)->copy_from(obj, source))

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SHIP_API_SHIP_PAIRING_RING_BUFFER_INTERFACE_H_
