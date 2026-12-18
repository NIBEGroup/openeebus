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
 * @brief ShipMdnsImpl Mock "class"
 */

#ifndef TESTS_UNIT_TESTS_MOCKS_SHIP_MDNS_SHIP_MDNS_IMPL_MOCK_H_
#define TESTS_UNIT_TESTS_MOCKS_SHIP_MDNS_SHIP_MDNS_IMPL_MOCK_H_

#include <gmock/gmock.h>

#include "src/common/eebus_malloc.h"
#include "src/ship/api/ship_mdns_impl_interface.h"

class ShipMdnsImplGMockInterface {
 public:
  virtual ~ShipMdnsImplGMockInterface() {};
  virtual void Destruct(ShipMdnsImplObject* self)                                                            = 0;
  virtual EebusError Start(ShipMdnsImplObject* self)                                                         = 0;
  virtual void Stop(ShipMdnsImplObject* self)                                                                = 0;
  virtual EebusError RegisterService(ShipMdnsImplObject* self)                                               = 0;
  virtual void DeregisterService(ShipMdnsImplObject* self)                                                   = 0;
  virtual EebusError StartPairingBrowse(ShipMdnsImplObject* self)                                            = 0;
  virtual void StopPairingBrowse(ShipMdnsImplObject* self)                                                   = 0;
  virtual EebusError RegisterPairingService(ShipMdnsImplObject* self, const ShipMdnsPairingService* service) = 0;
  virtual void DeregisterPairingService(ShipMdnsImplObject* self)                                            = 0;
};

class ShipMdnsImplGMock : public ShipMdnsImplGMockInterface {
 public:
  virtual ~ShipMdnsImplGMock() {};
  MOCK_METHOD1(Destruct, void(ShipMdnsImplObject*));
  MOCK_METHOD1(Start, EebusError(ShipMdnsImplObject*));
  MOCK_METHOD1(Stop, void(ShipMdnsImplObject*));
  MOCK_METHOD1(RegisterService, EebusError(ShipMdnsImplObject*));
  MOCK_METHOD1(DeregisterService, void(ShipMdnsImplObject*));
  MOCK_METHOD1(StartPairingBrowse, EebusError(ShipMdnsImplObject*));
  MOCK_METHOD1(StopPairingBrowse, void(ShipMdnsImplObject*));
  MOCK_METHOD2(RegisterPairingService, EebusError(ShipMdnsImplObject*, const ShipMdnsPairingService*));
  MOCK_METHOD1(DeregisterPairingService, void(ShipMdnsImplObject*));
};

typedef struct ShipMdnsImplMock {
  /** Implements the ShipMdnsImpl Interface */
  ShipMdnsImplObject obj;
  ShipMdnsImplGMock* gmock;
} ShipMdnsImplMock;

#define SHIP_MDNS_IMPL_MOCK(obj) ((ShipMdnsImplMock*)(obj))

ShipMdnsImplMock* ShipMdnsImplMockCreate(void);

#endif  // TESTS_UNIT_TESTS_MOCKS_SHIP_MDNS_SHIP_MDNS_IMPL_MOCK_H_
