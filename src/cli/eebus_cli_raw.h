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
 * @brief EEBUS CLI raw datagram command, for the tests of how a peer handles unexpected or broken messages
 *
 * raw <remote_ski> <datagram>
 *
 * Sends <datagram>, the rest of the line, to the connected remote device as it is. Nothing is built, parsed
 * or checked, so the datagram can be broken on purpose.
 *
 * The command exists only if the library is built with EEBUS_CLI_RAW (OPTION_INTEGRATION_TESTS). Without it
 * RawCliCreate() returns NULL and the CLI answers "raw CLI handler not set".
 */

#ifndef SRC_CLI_EEBUS_CLI_RAW_H_
#define SRC_CLI_EEBUS_CLI_RAW_H_

#include "src/cli/eebus_cli_handler_interface.h"
#include "src/common/eebus_malloc.h"
#include "src/service/api/eebus_service_interface.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

#ifdef EEBUS_CLI_RAW
/**
 * @brief Dynamically allocate and construct the raw datagram command handler
 * @param service Service instance whose remote devices the datagrams are sent to; borrowed, must outlive the handler
 * @return Pointer to the handler or NULL on failure
 */
EebusCliHandlerObject* RawCliCreate(EebusServiceObject* service);
#else
static inline EebusCliHandlerObject* RawCliCreate(EebusServiceObject* service) {
  (void)service;
  return NULL;
}
#endif  // EEBUS_CLI_RAW

static inline void RawCliDelete(EebusCliHandlerObject* raw_cli) {
  if (raw_cli != NULL) {
    EEBUS_CLI_HANDLER_DESTRUCT(raw_cli);
    EEBUS_FREE(raw_cli);
  }
}

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_CLI_EEBUS_CLI_RAW_H_
