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
 * @brief Ship Pairing Ring Buffer Mock "class"
 */

#ifndef TESTS_UNIT_TESTS_MOCKS_SHIP_SHIP_PAIRING_SHIP_PAIRING_RING_BUFFER_MOCK_H_
#define TESTS_UNIT_TESTS_MOCKS_SHIP_SHIP_PAIRING_SHIP_PAIRING_RING_BUFFER_MOCK_H_

#include <gmock/gmock.h>

#include "src/common/eebus_malloc.h"

#include "src/ship/api/ship_pairing_ring_buffer_interface.h"

class ShipPairingRingBufferGMockInterface {
 public:
  virtual ~ShipPairingRingBufferGMockInterface() {};
  virtual void Destruct(ShipPairingRingBufferObject* self)                                         = 0;
  virtual bool Contains(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry)          = 0;
  virtual bool HasCurrentEntry(const ShipPairingRingBufferObject* self)                            = 0;
  virtual void CopyTo(const ShipPairingRingBufferObject* self, ShipPairingRingBuffer* destination) = 0;
  virtual bool CopyFrom(ShipPairingRingBufferObject* self, const ShipPairingRingBuffer* source)    = 0;
  virtual void Add(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry)               = 0;
};

class ShipPairingRingBufferGMock : public ShipPairingRingBufferGMockInterface {
 public:
  virtual ~ShipPairingRingBufferGMock() {};
  MOCK_METHOD1(Destruct, void(ShipPairingRingBufferObject*));
  MOCK_METHOD2(Contains, bool(ShipPairingRingBufferObject*, const ShipPairingEntry*));
  MOCK_METHOD1(HasCurrentEntry, bool(const ShipPairingRingBufferObject*));
  MOCK_METHOD2(CopyTo, void(const ShipPairingRingBufferObject*, ShipPairingRingBuffer*));
  MOCK_METHOD2(CopyFrom, bool(ShipPairingRingBufferObject*, const ShipPairingRingBuffer*));
  MOCK_METHOD2(Add, void(ShipPairingRingBufferObject*, const ShipPairingEntry*));
};

typedef struct ShipPairingRingBufferMock {
  /** Implements the Ship Pairing Ring Buffer Interface */
  ShipPairingRingBufferObject obj;
  ShipPairingRingBufferGMock* gmock;
} ShipPairingRingBufferMock;

#define SHIP_PAIRING_RING_BUFFER_MOCK(obj) ((ShipPairingRingBufferMock*)(obj))

ShipPairingRingBufferMock* ShipPairingRingBufferMockCreate(void);

static inline void ShipPairingRingBufferMockDelete(ShipPairingRingBufferMock* self) {
  if (self != nullptr) {
    SHIP_PAIRING_RING_BUFFER_DESTRUCT(SHIP_PAIRING_RING_BUFFER_OBJECT(self));
    EEBUS_FREE(self);
  }
}

#endif  // TESTS_UNIT_TESTS_MOCKS_SHIP_SHIP_PAIRING_SHIP_PAIRING_RING_BUFFER_MOCK_H_
