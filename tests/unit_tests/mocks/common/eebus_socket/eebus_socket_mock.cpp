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
 * @brief EebusSocket mock implementation
 */

#include "eebus_socket_mock.h"

#include <gmock/gmock.h>

#include "src/common/eebus_errors.h"
#include "src/common/eebus_socket/eebus_socket_interface.h"

static void Destruct(EebusSocketObject* self);
static int SocketAccept(EebusSocketObject* self, EebusSocketObject** client);
static int SocketSetNonblock(EebusSocketObject* self);
static int SocketWait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us);
static int SocketRecv(EebusSocketObject* self, uint8_t* buf, size_t len);
static int SocketSend(EebusSocketObject* self, const uint8_t* buf, size_t len);
static void SocketShutdown(EebusSocketObject* self);
static void SocketClose(EebusSocketObject* self);

static const EebusSocketInterface eebus_socket_methods = {
    .destruct            = Destruct,
    .socket_accept       = SocketAccept,
    .socket_set_nonblock = SocketSetNonblock,
    .socket_wait         = SocketWait,
    .socket_recv         = SocketRecv,
    .socket_send         = SocketSend,
    .socket_shutdown     = SocketShutdown,
    .socket_close        = SocketClose,
};

static EebusError EebusSocketMockConstruct(EebusSocketMock* self);

EebusError EebusSocketMockConstruct(EebusSocketMock* self) {
  // Override "virtual functions table"
  EEBUS_SOCKET_INTERFACE(self) = &eebus_socket_methods;

  self->gmock = new EebusSocketGMock();
  if (self->gmock == nullptr) {
    return kEebusErrorMemoryAllocate;
  }

  return kEebusErrorOk;
}

EebusSocketMock* EebusSocketMockCreate(void) {
  EebusSocketMock* const mock = (EebusSocketMock*)EEBUS_MALLOC(sizeof(EebusSocketMock));
  if (mock == nullptr) {
    return nullptr;
  }

  if (EebusSocketMockConstruct(mock) != kEebusErrorOk) {
    EEBUS_FREE(mock);
    return nullptr;
  }

  return mock;
}

void Destruct(EebusSocketObject* self) {
  EebusSocketMock* const mock = EEBUS_SOCKET_MOCK(self);
  mock->gmock->Destruct(self);
  delete mock->gmock;
}

int SocketAccept(EebusSocketObject* self, EebusSocketObject** client) {
  return EEBUS_SOCKET_MOCK(self)->gmock->SocketAccept(self, client);
}

int SocketSetNonblock(EebusSocketObject* self) {
  return EEBUS_SOCKET_MOCK(self)->gmock->SocketSetNonblock(self);
}

int SocketWait(EebusSocketObject* self, bool wait_write, uint32_t timeout_us) {
  return EEBUS_SOCKET_MOCK(self)->gmock->SocketWait(self, wait_write, timeout_us);
}

int SocketRecv(EebusSocketObject* self, uint8_t* buf, size_t len) {
  return EEBUS_SOCKET_MOCK(self)->gmock->SocketRecv(self, buf, len);
}

int SocketSend(EebusSocketObject* self, const uint8_t* buf, size_t len) {
  return EEBUS_SOCKET_MOCK(self)->gmock->SocketSend(self, buf, len);
}

void SocketShutdown(EebusSocketObject* self) {
  EEBUS_SOCKET_MOCK(self)->gmock->SocketShutdown(self);
}

void SocketClose(EebusSocketObject* self) {
  EEBUS_SOCKET_MOCK(self)->gmock->SocketClose(self);
}
