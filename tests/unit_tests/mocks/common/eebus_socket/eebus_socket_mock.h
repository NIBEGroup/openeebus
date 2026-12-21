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
 * @brief EebusSocket Mock "class"
 */

#ifndef TESTS_UNIT_TESTS_MOCKS_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_MOCK_H_
#define TESTS_UNIT_TESTS_MOCKS_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_MOCK_H_

#include <gmock/gmock.h>

#include <memory>

#include "src/common/eebus_malloc.h"
#include "src/common/eebus_socket/eebus_socket_interface.h"

class EebusSocketGMockInterface {
 public:
  virtual ~EebusSocketGMockInterface() {};
  virtual void Destruct(EebusSocketObject* self)                                        = 0;
  virtual int SocketAccept(EebusSocketObject* self, EebusSocketObject** client)         = 0;
  virtual int SocketSetNonblock(EebusSocketObject* self)                                = 0;
  virtual int SocketWait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us) = 0;
  virtual int SocketRecv(EebusSocketObject* self, uint8_t* buf, size_t len)             = 0;
  virtual int SocketSend(EebusSocketObject* self, const uint8_t* buf, size_t len)       = 0;
  virtual void SocketShutdown(EebusSocketObject* self)                                  = 0;
  virtual void SocketClose(EebusSocketObject* self)                                     = 0;
};

class EebusSocketGMock : public EebusSocketGMockInterface {
 public:
  virtual ~EebusSocketGMock() {};
  MOCK_METHOD1(Destruct, void(EebusSocketObject*));
  MOCK_METHOD2(SocketAccept, int(EebusSocketObject*, EebusSocketObject**));
  MOCK_METHOD1(SocketSetNonblock, int(EebusSocketObject*));
  MOCK_METHOD3(SocketWait, int(EebusSocketObject*, bool, uint32_t));
  MOCK_METHOD3(SocketRecv, int(EebusSocketObject*, uint8_t*, size_t));
  MOCK_METHOD3(SocketSend, int(EebusSocketObject*, const uint8_t*, size_t));
  MOCK_METHOD1(SocketShutdown, void(EebusSocketObject*));
  MOCK_METHOD1(SocketClose, void(EebusSocketObject*));
};

typedef struct EebusSocketMock {
  /** Implements the EebusSocket Interface */
  EebusSocketObject obj;
  EebusSocketGMock* gmock;
} EebusSocketMock;

#define EEBUS_SOCKET_MOCK(obj) ((EebusSocketMock*)(obj))

/**
 * @brief Creates a socket mock
 * @return The mock, which the code under test deletes with EebusSocketDelete() if it owns it, or the test with
 *         EebusSocketMockDelete(). NULL on failure.
 */
EebusSocketMock* EebusSocketMockCreate(void);

static inline void EebusSocketMockDelete(EebusSocketMock* self) {
  if (self != nullptr) {
    EEBUS_SOCKET_DESTRUCT(EEBUS_SOCKET_OBJECT(self));
    EEBUS_FREE(self);
  }
}

#endif  // TESTS_UNIT_TESTS_MOCKS_COMMON_EEBUS_SOCKET_EEBUS_SOCKET_MOCK_H_
