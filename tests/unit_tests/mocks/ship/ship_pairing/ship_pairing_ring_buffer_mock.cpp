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
 * @brief Ship Pairing Ring Buffer mock implementation
 */

#include "ship_pairing_ring_buffer_mock.h"

#include <gmock/gmock.h>

#include "src/common/eebus_malloc.h"
#include "src/ship/api/ship_pairing_ring_buffer_interface.h"

static void Destruct(ShipPairingRingBufferObject* self);
static bool Contains(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry);
static void Add(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry);

static bool HasCurrentEntry(const ShipPairingRingBufferObject* self);
static void CopyTo(const ShipPairingRingBufferObject* self, ShipPairingRingBuffer* destination);
static bool CopyFrom(ShipPairingRingBufferObject* self, const ShipPairingRingBuffer* source);
static const ShipPairingRingBufferInterface ship_pairing_ring_buffer_methods = {
    .destruct          = Destruct,
    .contains          = Contains,
    .add               = Add,
    .has_current_entry = HasCurrentEntry,
    .copy_to           = CopyTo,
    .copy_from         = CopyFrom,
};

static void ShipPairingRingBufferMockConstruct(ShipPairingRingBufferMock* self);

void ShipPairingRingBufferMockConstruct(ShipPairingRingBufferMock* self) {
  // Override "virtual functions table"
  SHIP_PAIRING_RING_BUFFER_INTERFACE(self) = &ship_pairing_ring_buffer_methods;
}

ShipPairingRingBufferMock* ShipPairingRingBufferMockCreate(void) {
  ShipPairingRingBufferMock* const mock = (ShipPairingRingBufferMock*)EEBUS_MALLOC(sizeof(ShipPairingRingBufferMock));

  if (mock == nullptr) {
    return nullptr;
  }

  ShipPairingRingBufferMockConstruct(mock);

  mock->gmock = new ShipPairingRingBufferGMock();

  return mock;
}

void Destruct(ShipPairingRingBufferObject* self) {
  ShipPairingRingBufferMock* const mock = SHIP_PAIRING_RING_BUFFER_MOCK(self);
  mock->gmock->Destruct(self);
  delete mock->gmock;
}

bool Contains(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry) {
  ShipPairingRingBufferMock* const mock = SHIP_PAIRING_RING_BUFFER_MOCK(self);
  return mock->gmock->Contains(self, entry);
}

void Add(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry) {
  ShipPairingRingBufferMock* const mock = SHIP_PAIRING_RING_BUFFER_MOCK(self);
  mock->gmock->Add(self, entry);
}

bool HasCurrentEntry(const ShipPairingRingBufferObject* self) {
  return SHIP_PAIRING_RING_BUFFER_MOCK(self)->gmock->HasCurrentEntry(self);
}

void CopyTo(const ShipPairingRingBufferObject* self, ShipPairingRingBuffer* destination) {
  SHIP_PAIRING_RING_BUFFER_MOCK(self)->gmock->CopyTo(self, destination);
}

bool CopyFrom(ShipPairingRingBufferObject* self, const ShipPairingRingBuffer* source) {
  return SHIP_PAIRING_RING_BUFFER_MOCK(self)->gmock->CopyFrom(self, source);
}
