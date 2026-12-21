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
 * @brief Ship Pairing mock implementation
 */

#include "ship_pairing_mock.h"

#include <gmock/gmock.h>

#include "src/common/eebus_errors.h"
#include "src/ship/api/ship_pairing_interface.h"

static void Destruct(ShipPairingObject* self);
static ShipPairingResult Evaluate(ShipPairingObject* self, const ShipPairingEntry* entry);
static bool IsAddCuActivated(const ShipPairingObject* self);
static void ActivateAddCu(ShipPairingObject* self);
static void DeactivateAddCu(ShipPairingObject* self);
static void NotifyMessageExchange(ShipPairingObject* self);
static bool HasTrustedPeer(const ShipPairingObject* self);
static void GetRingBuffer(const ShipPairingObject* self, ShipPairingRingBuffer* ring_buffer);
static void SetRingBuffer(ShipPairingObject* self, const ShipPairingRingBuffer* ring_buffer);
static void SetSecret(ShipPairingObject* self, const uint8_t* secret, size_t secret_size);
static void SetSupportedCurves(ShipPairingObject* self, uint32_t curves);
static void SetEnabledCallback(ShipPairingObject* self, OnShipPairingEnabledCallback cb, void* ctx);
static void
SetMessageExchangeStatusCallback(ShipPairingObject* self, ShipPairingMessageExchangeStatusCallback cb, void* ctx);
static bool IsEnabled(const ShipPairingObject* self);

static const ShipPairingInterface ship_pairing_methods = {
    .destruct                             = Destruct,
    .evaluate                             = Evaluate,
    .is_add_cu_activated                  = IsAddCuActivated,
    .activate_add_cu                      = ActivateAddCu,
    .deactivate_add_cu                    = DeactivateAddCu,
    .notify_message_exchange              = NotifyMessageExchange,
    .has_trusted_peer                     = HasTrustedPeer,
    .get_ring_buffer                      = GetRingBuffer,
    .set_ring_buffer                      = SetRingBuffer,
    .set_secret                           = SetSecret,
    .set_supported_curves                 = SetSupportedCurves,
    .set_enabled_callback                 = SetEnabledCallback,
    .set_message_exchange_status_callback = SetMessageExchangeStatusCallback,
    .is_enabled                           = IsEnabled,
};

static EebusError ShipPairingMockConstruct(ShipPairingMock* self);

EebusError ShipPairingMockConstruct(ShipPairingMock* self) {
  SHIP_PAIRING_INTERFACE(self) = &ship_pairing_methods;

  self->gmock = new ShipPairingGMock();
  if (self->gmock == nullptr) {
    return kEebusErrorMemoryAllocate;
  }
  return kEebusErrorOk;
}

ShipPairingMock* ShipPairingMockCreate(void) {
  ShipPairingMock* const mock = (ShipPairingMock*)EEBUS_MALLOC(sizeof(ShipPairingMock));
  if (mock == nullptr) {
    return nullptr;
  }

  if (ShipPairingMockConstruct(mock) != kEebusErrorOk) {
    EEBUS_FREE(mock);
    return nullptr;
  }

  return mock;
}

void Destruct(ShipPairingObject* self) {
  ShipPairingMock* const mock = SHIP_PAIRING_MOCK(self);
  mock->gmock->Destruct(self);
  delete mock->gmock;
}

ShipPairingResult Evaluate(ShipPairingObject* self, const ShipPairingEntry* entry) {
  return SHIP_PAIRING_MOCK(self)->gmock->Evaluate(self, entry);
}

bool IsAddCuActivated(const ShipPairingObject* self) {
  return SHIP_PAIRING_MOCK(self)->gmock->IsAddCuActivated(self);
}

void ActivateAddCu(ShipPairingObject* self) {
  SHIP_PAIRING_MOCK(self)->gmock->ActivateAddCu(self);
}

void DeactivateAddCu(ShipPairingObject* self) {
  SHIP_PAIRING_MOCK(self)->gmock->DeactivateAddCu(self);
}

void NotifyMessageExchange(ShipPairingObject* self) {
  SHIP_PAIRING_MOCK(self)->gmock->NotifyMessageExchange(self);
}

bool HasTrustedPeer(const ShipPairingObject* self) {
  return SHIP_PAIRING_MOCK(self)->gmock->HasTrustedPeer(self);
}

void GetRingBuffer(const ShipPairingObject* self, ShipPairingRingBuffer* ring_buffer) {
  SHIP_PAIRING_MOCK(self)->gmock->GetRingBuffer(self, ring_buffer);
}

void SetRingBuffer(ShipPairingObject* self, const ShipPairingRingBuffer* ring_buffer) {
  SHIP_PAIRING_MOCK(self)->gmock->SetRingBuffer(self, ring_buffer);
}

void SetSecret(ShipPairingObject* self, const uint8_t* secret, size_t secret_size) {
  SHIP_PAIRING_MOCK(self)->gmock->SetSecret(self, secret, secret_size);
}

void SetSupportedCurves(ShipPairingObject* self, uint32_t curves) {
  SHIP_PAIRING_MOCK(self)->gmock->SetSupportedCurves(self, curves);
}

void SetEnabledCallback(ShipPairingObject* self, OnShipPairingEnabledCallback cb, void* ctx) {
  SHIP_PAIRING_MOCK(self)->gmock->SetEnabledCallback(self, cb, ctx);
}

void SetMessageExchangeStatusCallback(ShipPairingObject* self, ShipPairingMessageExchangeStatusCallback cb, void* ctx) {
  SHIP_PAIRING_MOCK(self)->gmock->SetMessageExchangeStatusCallback(self, cb, ctx);
}

bool IsEnabled(const ShipPairingObject* self) {
  return SHIP_PAIRING_MOCK(self)->gmock->IsEnabled(self);
}
