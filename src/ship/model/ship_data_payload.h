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
 * @brief SHIP data payload type: stores a raw JSON value verbatim.
 */

#ifndef SRC_SHIP_MODEL_SHIP_DATA_PAYLOAD_H_
#define SRC_SHIP_MODEL_SHIP_DATA_PAYLOAD_H_

#include "src/common/api/eebus_data_interface.h"
#include "src/common/message_buffer.h"
#include "src/common/struct_util.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Holds a raw, null-terminated JSON string (e.g. a SPINE payload).
 * Ownership of the buffer is managed by @c buf; it is released via
 * @c MessageBufferRelease when the struct is deleted via @c EEBUS_DATA_DELETE.
 */
typedef struct {
  MessageBuffer datagram_buf; /**< Owned raw JSON payload (null-terminated data) */
} ShipDataPayload;

/** @brief EebusData vtable for ShipDataPayload. */
extern const EebusDataInterface eebus_data_ship_data_payload_methods;

/**
 * @brief EebusData configuration macro for a ShipDataPayload field.
 *
 * @param ed_name       JSON key name
 * @param struct_name   Name of the enclosing struct
 * @param struct_field  Field name within @p struct_name (must be @c ShipDataPayload*)
 */
#define EEBUS_DATA_SHIP_DATA_PAYLOAD(ed_name, struct_name, struct_field) \
  {                                                                      \
      .interface_ = &eebus_data_ship_data_payload_methods,               \
      .name       = ed_name,                                             \
      .offset     = STRUCT_MEMBER_OFFSET(struct_name, struct_field),     \
      .size       = sizeof(ShipDataPayload),                             \
  }

#ifdef __cplusplus
}
#endif

#endif  // SRC_SHIP_MODEL_SHIP_DATA_PAYLOAD_H_
