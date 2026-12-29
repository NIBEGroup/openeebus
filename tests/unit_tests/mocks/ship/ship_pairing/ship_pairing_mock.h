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
 * @brief Ship Pairing Mock "class"
 */

#ifndef TESTS_UNIT_TESTS_MOCKS_SHIP_SHIP_PAIRING_SHIP_PAIRING_MOCK_H_
#define TESTS_UNIT_TESTS_MOCKS_SHIP_SHIP_PAIRING_SHIP_PAIRING_MOCK_H_

#include <gmock/gmock.h>

#include <memory>

#include "src/common/eebus_malloc.h"
#include "src/ship/api/ship_pairing_interface.h"

class ShipPairingGMockInterface {
 public:
  virtual ~ShipPairingGMockInterface() {};
  virtual void Destruct(ShipPairingObject* self)                                                       = 0;
  virtual ShipPairingResult Evaluate(ShipPairingObject* self, const ShipPairingEntry* entry)           = 0;
  virtual bool IsAddCuActivated(const ShipPairingObject* self)                                         = 0;
  virtual void ActivateAddCu(ShipPairingObject* self)                                                  = 0;
  virtual void DeactivateAddCu(ShipPairingObject* self)                                                = 0;
  virtual void NotifyMessageExchange(ShipPairingObject* self)                                          = 0;
  virtual bool HasTrustedPeer(const ShipPairingObject* self)                                           = 0;
  virtual void GetRingBuffer(const ShipPairingObject* self, ShipPairingRingBuffer* ring_buffer)        = 0;
  virtual void SetRingBuffer(ShipPairingObject* self, const ShipPairingRingBuffer* ring_buffer)        = 0;
  virtual void SetSecret(ShipPairingObject* self, const uint8_t* secret, size_t secret_size)           = 0;
  virtual void SetSupportedCurves(ShipPairingObject* self, uint32_t curves)                            = 0;
  virtual void SetEnabledCallback(ShipPairingObject* self, OnShipPairingEnabledCallback cb, void* ctx) = 0;
  virtual void
  SetMessageExchangeStatusCallback(ShipPairingObject* self, ShipPairingMessageExchangeStatusCallback cb, void* ctx)
      = 0;
  virtual bool IsEnabled(const ShipPairingObject* self) = 0;
};

class ShipPairingGMock : public ShipPairingGMockInterface {
 public:
  virtual ~ShipPairingGMock() {};
  MOCK_METHOD1(Destruct, void(ShipPairingObject*));
  MOCK_METHOD2(Evaluate, ShipPairingResult(ShipPairingObject*, const ShipPairingEntry*));
  MOCK_METHOD1(IsAddCuActivated, bool(const ShipPairingObject*));
  MOCK_METHOD1(ActivateAddCu, void(ShipPairingObject*));
  MOCK_METHOD1(DeactivateAddCu, void(ShipPairingObject*));
  MOCK_METHOD1(NotifyMessageExchange, void(ShipPairingObject*));
  MOCK_METHOD1(HasTrustedPeer, bool(const ShipPairingObject*));
  MOCK_METHOD2(GetRingBuffer, void(const ShipPairingObject*, ShipPairingRingBuffer*));
  MOCK_METHOD2(SetRingBuffer, void(ShipPairingObject*, const ShipPairingRingBuffer*));
  MOCK_METHOD3(SetSecret, void(ShipPairingObject*, const uint8_t*, size_t));
  MOCK_METHOD2(SetSupportedCurves, void(ShipPairingObject*, uint32_t));
  MOCK_METHOD3(SetEnabledCallback, void(ShipPairingObject*, OnShipPairingEnabledCallback, void*));
  MOCK_METHOD3(
      SetMessageExchangeStatusCallback,
      void(ShipPairingObject*, ShipPairingMessageExchangeStatusCallback, void*)
  );
  MOCK_METHOD1(IsEnabled, bool(const ShipPairingObject*));
};

typedef struct ShipPairingMock {
  /** Implements the Ship Pairing Interface */
  ShipPairingObject obj;
  ShipPairingGMock* gmock;
} ShipPairingMock;

#define SHIP_PAIRING_MOCK(obj) ((ShipPairingMock*)(obj))

ShipPairingMock* ShipPairingMockCreate(void);

static inline void ShipPairingMockDelete(ShipPairingMock* self) {
  if (self != nullptr) {
    SHIP_PAIRING_DESTRUCT(SHIP_PAIRING_OBJECT(self));
    EEBUS_FREE(self);
  }
}

#endif  // TESTS_UNIT_TESTS_MOCKS_SHIP_SHIP_PAIRING_SHIP_PAIRING_MOCK_H_
