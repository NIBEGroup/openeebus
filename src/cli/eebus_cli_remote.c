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
 * @brief EEBUS CLI remote command handling
 */

#include "src/cli/eebus_cli_remote.h"

#include <stdio.h>
#include <string.h>

typedef struct RemoteCli RemoteCli;

struct RemoteCli {
  /** Implements the EEBUS CLI Handler Interface */
  EebusCliHandlerObject obj;

  EebusServiceObject* service;
};

#define REMOTE_CLI(obj) ((RemoteCli*)(obj))

static void Destruct(EebusCliHandlerObject* self);
static void HandleCmd(const EebusCliHandlerObject* self, const char* const* tokens, size_t num_tokens);

static const EebusCliHandlerInterface remote_cli_methods = {
    .destruct   = Destruct,
    .handle_cmd = HandleCmd,
};

static EebusError RemoteCliConstruct(RemoteCli* self, EebusServiceObject* service);

EebusError RemoteCliConstruct(RemoteCli* self, EebusServiceObject* service) {
  EEBUS_CLI_HANDLER_INTERFACE(self) = &remote_cli_methods;

  self->service = service;

  return (service != NULL) ? kEebusErrorOk : kEebusErrorInputArgumentNull;
}

EebusCliHandlerObject* RemoteCliCreate(EebusServiceObject* service) {
  RemoteCli* const remote_cli = (RemoteCli*)EEBUS_MALLOC(sizeof(RemoteCli));
  if (remote_cli == NULL) {
    return NULL;
  }

  if (RemoteCliConstruct(remote_cli, service) != kEebusErrorOk) {
    RemoteCliDelete(EEBUS_CLI_HANDLER_OBJECT(remote_cli));
    return NULL;
  }

  return EEBUS_CLI_HANDLER_OBJECT(remote_cli);
}

void Destruct(EebusCliHandlerObject* self) {
  REMOTE_CLI(self)->service = NULL;
}

static void PrintUsage(void) {
  printf("Usage:\n");
  printf("  remote add <ski>       trust the remote device with this SKI\n");
  printf("  remote remove <ski>    stop trusting the remote device with this SKI\n");
}

void HandleCmd(const EebusCliHandlerObject* self, const char* const* tokens, size_t num_tokens) {
  const RemoteCli* const remote_cli = REMOTE_CLI(self);

  if ((num_tokens != 3) || (tokens[1] == NULL) || (tokens[2] == NULL) || (tokens[2][0] == '\0')) {
    PrintUsage();
    return;
  }

  if (strcmp(tokens[1], "add") == 0) {
    EEBUS_SERVICE_REGISTER_REMOTE_SKI(remote_cli->service, tokens[2], true);
    printf("Remote %s registration requested\n", tokens[2]);
  } else if (strcmp(tokens[1], "remove") == 0) {
    EEBUS_SERVICE_UNREGISTER_REMOTE_SKI(remote_cli->service, tokens[2]);
    printf("Remote %s unregistration requested\n", tokens[2]);
  } else {
    PrintUsage();
  }
}
