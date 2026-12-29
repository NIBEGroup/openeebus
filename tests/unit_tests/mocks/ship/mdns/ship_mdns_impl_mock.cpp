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
 * @brief ShipMdnsImpl mock implementation
 */

#include "ship_mdns_impl_mock.h"

#include <gmock/gmock.h>

static void Destruct(ShipMdnsImplObject* self);
static EebusError Start(ShipMdnsImplObject* self);
static void Stop(ShipMdnsImplObject* self);
static EebusError RegisterService(ShipMdnsImplObject* self);
static void DeregisterService(ShipMdnsImplObject* self);
static EebusError StartPairingBrowse(ShipMdnsImplObject* self);
static void StopPairingBrowse(ShipMdnsImplObject* self);
static EebusError RegisterPairingService(ShipMdnsImplObject* self, const ShipMdnsPairingService* service);
static void DeregisterPairingService(ShipMdnsImplObject* self);

static const ShipMdnsImplInterface ship_mdns_impl_methods = {
    .destruct                   = Destruct,
    .start                      = Start,
    .stop                       = Stop,
    .register_service           = RegisterService,
    .deregister_service         = DeregisterService,
    .start_pairing_browse       = StartPairingBrowse,
    .stop_pairing_browse        = StopPairingBrowse,
    .register_pairing_service   = RegisterPairingService,
    .deregister_pairing_service = DeregisterPairingService,
};

ShipMdnsImplMock* ShipMdnsImplMockCreate(void) {
  ShipMdnsImplMock* const mock = (ShipMdnsImplMock*)EEBUS_MALLOC(sizeof(ShipMdnsImplMock));
  if (mock == nullptr) {
    return nullptr;
  }

  // Override "virtual functions table"
  SHIP_MDNS_IMPL_INTERFACE(mock) = &ship_mdns_impl_methods;

  mock->gmock = new ShipMdnsImplGMock();
  if (mock->gmock == nullptr) {
    EEBUS_FREE(mock);
    return nullptr;
  }

  return mock;
}

void Destruct(ShipMdnsImplObject* self) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  mock->gmock->Destruct(self);
  delete mock->gmock;
}

EebusError Start(ShipMdnsImplObject* self) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  return mock->gmock->Start(self);
}

void Stop(ShipMdnsImplObject* self) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  mock->gmock->Stop(self);
}

EebusError RegisterService(ShipMdnsImplObject* self) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  return mock->gmock->RegisterService(self);
}

void DeregisterService(ShipMdnsImplObject* self) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  mock->gmock->DeregisterService(self);
}

EebusError StartPairingBrowse(ShipMdnsImplObject* self) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  return mock->gmock->StartPairingBrowse(self);
}

void StopPairingBrowse(ShipMdnsImplObject* self) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  mock->gmock->StopPairingBrowse(self);
}

EebusError RegisterPairingService(ShipMdnsImplObject* self, const ShipMdnsPairingService* service) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  return mock->gmock->RegisterPairingService(self, service);
}

void DeregisterPairingService(ShipMdnsImplObject* self) {
  ShipMdnsImplMock* const mock = SHIP_MDNS_IMPL_MOCK(self);
  mock->gmock->DeregisterPairingService(self);
}
