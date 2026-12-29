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
 * @brief Ship Message utility implementation
 */

#include "src/ship/model/ship_message.h"
#include "src/common/api/eebus_data_interface.h"

#include "src/ship/model/ship_message.inc"

char* ShipMessagePrintUnformatted(const ShipMessage* ship_msg) {
  if (ship_msg == NULL) {
    return NULL;
  }

  return EEBUS_DATA_PRINT_UNFORMATTED(&ship_message_root_cfg, &ship_msg);
}

ShipMessage* ShipMessageParse(const char* s) {
  if (s == NULL) {
    return NULL;
  }

  return (ShipMessage*)EEBUS_DATA_PARSE(&ship_message_root_cfg, s);
}

void ShipMessageDelete(ShipMessage* msg) {
  EEBUS_DATA_DELETE(&ship_message_root_cfg, &msg);
}
