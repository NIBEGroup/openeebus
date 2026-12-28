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
 * @brief EEBUS CLI raw datagram command handling
 */

#include "src/cli/eebus_cli_raw.h"

#include <stdio.h>

#include "src/spine/api/device_local_interface.h"
#include "src/spine/api/device_remote_interface.h"
#include "src/spine/api/sender_interface.h"

typedef struct RawCli RawCli;

struct RawCli {
  /** Implements the EEBUS CLI Handler Interface */
  EebusCliHandlerObject obj;

  EebusServiceObject* service;
};

#define RAW_CLI(obj) ((RawCli*)(obj))

static void Destruct(EebusCliHandlerObject* self);
static void HandleCmd(const EebusCliHandlerObject* self, const char* const* tokens, size_t num_tokens);

static const EebusCliHandlerInterface raw_cli_methods = {
    .destruct   = Destruct,
    .handle_cmd = HandleCmd,
};

static EebusError RawCliConstruct(RawCli* self, EebusServiceObject* service);

EebusError RawCliConstruct(RawCli* self, EebusServiceObject* service) {
  EEBUS_CLI_HANDLER_INTERFACE(self) = &raw_cli_methods;

  self->service = service;

  return (service != NULL) ? kEebusErrorOk : kEebusErrorInputArgumentNull;
}

EebusCliHandlerObject* RawCliCreate(EebusServiceObject* service) {
  RawCli* const raw_cli = (RawCli*)EEBUS_MALLOC(sizeof(RawCli));
  if (raw_cli == NULL) {
    return NULL;
  }

  if (RawCliConstruct(raw_cli, service) != kEebusErrorOk) {
    RawCliDelete(EEBUS_CLI_HANDLER_OBJECT(raw_cli));
    return NULL;
  }

  return EEBUS_CLI_HANDLER_OBJECT(raw_cli);
}

void Destruct(EebusCliHandlerObject* self) {
  RAW_CLI(self)->service = NULL;
}

void HandleCmd(const EebusCliHandlerObject* self, const char* const* tokens, size_t num_tokens) {
  const RawCli* const raw_cli = RAW_CLI(self);

  // tokens[2] is the whole rest of the line, the CLI does not split it
  if ((num_tokens != 3) || (tokens[1] == NULL) || (tokens[2] == NULL)) {
    printf("Usage: raw <remote_ski> <datagram>\n");
    return;
  }

  DeviceLocalObject* const device_local = EEBUS_SERVICE_GET_LOCAL_DEVICE(raw_cli->service);
  if (device_local == NULL) {
    printf("Raw: the local device is not available\n");
    return;
  }

  // The remote device can be removed and its sender is also used by the thread that handles the received messages:
  // look it up and send under the lock of the local device
  EebusError err = kEebusErrorNoChange;
  DEVICE_LOCAL_LOCK(device_local);
  DeviceRemoteObject* const remote_device = DEVICE_LOCAL_GET_REMOTE_DEVICE_WITH_SKI(device_local, tokens[1]);
  if (remote_device != NULL) {
    err = SEND_RAW(DEVICE_REMOTE_GET_SENDER(remote_device), tokens[2]);
  }

  DEVICE_LOCAL_UNLOCK(device_local);

  if (err == kEebusErrorNoChange) {
    printf("Raw: remote device %s is not connected\n", tokens[1]);
    return;
  }

  printf("Raw datagram sent, result %d\n", (int)err);
}
