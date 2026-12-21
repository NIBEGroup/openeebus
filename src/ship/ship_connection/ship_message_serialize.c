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
 * @brief Ship Message Serialize implementation (EebusData-based)
 */

#include "src/ship/ship_connection/ship_message_serialize.h"

#include <string.h>

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/message_buffer.h"
#include "src/ship/model/ship_message.h"

typedef struct ShipMessageSerialize ShipMessageSerialize;

struct ShipMessageSerialize {
  /** Implements the Ship Message Serialize Interface */
  ShipMessageSerializeObject obj;

  MessageBuffer buf;
};

#define SHIP_MESSAGE_SERIALIZE(obj) ((ShipMessageSerialize*)(obj))

static void Destruct(ShipMessageSerializeObject* self);
static MessageBuffer* GetBuffer(const ShipMessageSerializeObject* self);

static const ShipMessageSerializeInterface ship_message_serialize_methods = {
    .destruct   = Destruct,
    .get_buffer = GetBuffer,
};

static void DeallocateBuffer(void* p);
static MsgType GetMsgTypeWithValueType(MsgValueType value_type);
static bool StringToShipMessage(char* s, MessageBuffer* buf, MsgType msg_type);

static EebusError ShipMessageSerializeConstruct(ShipMessageSerialize* self, const void* value, MsgValueType value_type);

static void DeallocateBuffer(void* p) {
  EEBUS_FREE(p);
}

static MsgType GetMsgTypeWithValueType(MsgValueType value_type) {
  if (value_type == kSmeClose) {
    return kMsgTypeEnd;
  } else if (value_type == kData) {
    return kMsgTypeData;
  } else {
    return kMsgTypeControl;
  }
}

static bool StringToShipMessage(char* s, MessageBuffer* buf, MsgType msg_type) {
  if ((s == NULL) || (buf == NULL)) {
    return false;
  }

  size_t len = strlen(s);

  if (len < 2) {
    return false;
  }

  for (size_t i = len; i >= 1; --i) {
    s[i] = s[i - 1];
  }

  s[0] = (char)msg_type;

  MessageBufferInitWithDeallocator(buf, (uint8_t*)s, len + 1, DeallocateBuffer);
  return true;
}

static EebusError
ShipMessageSerializeConstruct(ShipMessageSerialize* self, const void* value, MsgValueType value_type) {
  SHIP_MESSAGE_SERIALIZE_INTERFACE(self) = &ship_message_serialize_methods;

  MessageBufferInitWithDeallocator(&self->buf, NULL, 0, DeallocateBuffer);

  if (value == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  if ((value_type < kSmeHello) || (value_type > kSmeClose)) {
    return kEebusErrorInputArgument;
  }

  const ShipMessage ship_msg = {.value = (void*)value, .value_type_id = (int32_t)value_type};

  char* const s = ShipMessagePrintUnformatted(&ship_msg);
  if (!StringToShipMessage(s, &self->buf, GetMsgTypeWithValueType(value_type))) {
    EEBUS_FREE(s);
    return kEebusErrorParse;
  }

  return kEebusErrorOk;
}

ShipMessageSerializeObject* ShipMessageSerializeCreate(const void* value, MsgValueType value_type) {
  ShipMessageSerialize* const ship_message_serialize
      = (ShipMessageSerialize*)EEBUS_MALLOC(sizeof(ShipMessageSerialize));
  if (ship_message_serialize == NULL) {
    return NULL;
  }

  if (ShipMessageSerializeConstruct(ship_message_serialize, value, value_type) != kEebusErrorOk) {
    ShipMessageSerializeDelete(SHIP_MESSAGE_SERIALIZE_OBJECT(ship_message_serialize));
    return NULL;
  }

  return SHIP_MESSAGE_SERIALIZE_OBJECT(ship_message_serialize);
}

static void Destruct(ShipMessageSerializeObject* self) {
  ShipMessageSerialize* const serialize = SHIP_MESSAGE_SERIALIZE(self);

  MessageBufferRelease(&serialize->buf);
}

static MessageBuffer* GetBuffer(const ShipMessageSerializeObject* self) {
  ShipMessageSerialize* const serialize = SHIP_MESSAGE_SERIALIZE(self);

  return (serialize->buf.data != NULL) ? &serialize->buf : NULL;
}
