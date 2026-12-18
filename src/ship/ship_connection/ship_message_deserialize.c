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
 * @brief Ship Message Deserialize implementation
 */

#include "src/ship/ship_connection/ship_message_deserialize.h"

#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/message_buffer.h"
#include "src/ship/model/ship_message.h"

typedef struct ShipMessageDeserialize ShipMessageDeserialize;

struct ShipMessageDeserialize {
  /** Implements the Ship Message Deserialize Interface */
  ShipMessageDeserializeObject obj;

  ShipMessage* ship_msg;
};

#define SHIP_MESSAGE_DESERIALIZE(obj) ((ShipMessageDeserialize*)(obj))

static void Destruct(ShipMessageDeserializeObject* self);
static MsgValueType GetValueType(const ShipMessageDeserializeObject* self);
static void* GetValue(const ShipMessageDeserializeObject* self);

static const ShipMessageDeserializeInterface ship_message_deserialize_methods = {
    .destruct       = Destruct,
    .get_value_type = GetValueType,
    .get_value      = GetValue,
};

static EebusError ShipMessageDeserializeConstruct(ShipMessageDeserialize* self, MessageBuffer* buf);

bool ShipMessageToString(MessageBuffer* buf) {
  if (buf == NULL) {
    return false;
  }

  if (buf->data == NULL || buf->data_size < 2) {
    return false;
  }

  for (size_t i = 0; i < buf->data_size - 1; ++i) {
    buf->data[i] = buf->data[i + 1];
  }

  buf->data[buf->data_size - 1] = '\0';
  return true;
}

EebusError ShipMessageDeserializeConstruct(ShipMessageDeserialize* self, MessageBuffer* buf) {
  // Override "virtual functions table"
  SHIP_MESSAGE_DESERIALIZE_INTERFACE(self) = &ship_message_deserialize_methods;

  self->ship_msg = NULL;

  if (buf == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  if (!ShipMessageToString(buf)) {
    return kEebusErrorInputArgument;
  }

  self->ship_msg = ShipMessageParse((const char*)buf->data);
  if (self->ship_msg == NULL) {
    return kEebusErrorParse;
  }

  return kEebusErrorOk;
}

ShipMessageDeserializeObject* ShipMessageDeserializeCreate(MessageBuffer* buf) {
  ShipMessageDeserialize* const ship_message_deserialize
      = (ShipMessageDeserialize*)EEBUS_MALLOC(sizeof(ShipMessageDeserialize));
  if (ship_message_deserialize == NULL) {
    return NULL;
  }

  if (ShipMessageDeserializeConstruct(ship_message_deserialize, buf) != kEebusErrorOk) {
    ShipMessageDeserializeDelete(SHIP_MESSAGE_DESERIALIZE_OBJECT(ship_message_deserialize));
    return NULL;
  }

  return SHIP_MESSAGE_DESERIALIZE_OBJECT(ship_message_deserialize);
}

static void Destruct(ShipMessageDeserializeObject* self) {
  ShipMessageDeserialize* const deserialize = SHIP_MESSAGE_DESERIALIZE(self);

  ShipMessageDelete(deserialize->ship_msg);
  deserialize->ship_msg = NULL;
}

static void* GetValue(const ShipMessageDeserializeObject* self) {
  const ShipMessageDeserialize* const deserialize = SHIP_MESSAGE_DESERIALIZE(self);

  return (deserialize->ship_msg != NULL) ? deserialize->ship_msg->value : NULL;
}

static MsgValueType GetValueType(const ShipMessageDeserializeObject* self) {
  const ShipMessageDeserialize* const deserialize = SHIP_MESSAGE_DESERIALIZE(self);

  return (deserialize->ship_msg != NULL) ? (MsgValueType)deserialize->ship_msg->value_type_id : kValueUndefined;
}
