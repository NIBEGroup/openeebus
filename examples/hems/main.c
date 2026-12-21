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
 * @file main.cpp
 * @brief Heat Pump example main function
 */

#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "examples/hems/hems.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/common/string_util.h"
#include "src/ship/tls_certificate/tls_certificate.h"

static bool should_terminate = false;

static HemsObject* hems = NULL;

void PrintUsage() {
  printf("Usage:\n");
  printf("  hems <port> <remote_ski> <cert> <pkey> [role] [--remote <ski>...]\n");
  printf("  role: \"client\", \"server\", or \"auto\" (default: auto)\n");
  printf("  --remote <ski>: register additional remote SKIs\n");
}

void GracefulTerminate(int signal) {
  should_terminate = ((signal == SIGTERM) || (signal == SIGINT));
}

void MainLoop() {
  char cmd[200] = "";

  // Ctrl + C from the console
  signal(SIGINT, &GracefulTerminate);
  // Default signal for kill utility
  signal(SIGTERM, &GracefulTerminate);

  while (!should_terminate) {
    if (fgets(cmd, sizeof(cmd), stdin)) {
      if (strncmp(cmd, "exit", 4) == 0 && (cmd[4] == '\n' || cmd[4] == '\r' || cmd[4] == '\0')) {
        should_terminate = true;
      } else {
        HemsHandleCmd(hems, cmd);
      }
    }
  }
}

int main(int argc, char** argv) {
  if (argc < 5) {
    PrintUsage();
    return -1;
  }

  uint16_t port = 0;
  if (!StringToUint16(argv[1], &port) || (port == 0)) {
    PrintUsage();
    return -1;
  }

  const char* const remote_ski = argv[2];
  const char* const cert       = argv[3];
  const char* const pkey       = argv[4];

  // argv[5] is optional role — only if it doesn't look like a flag
  int extra_start  = 5;
  const char* role = "auto";
  if (argc > 5 && strncmp(argv[5], "--", 2) != 0) {
    role        = argv[5];
    extra_start = 6;
  }

  TlsCertificateObject* const tls_cert = TlsCertificateLoadX509KeyPair(cert, pkey);
  if (tls_cert == NULL) {
    printf("Failed to load TLS certificate and private key!\n");
    return -1;
  }

  hems = HemsOpen(port, role, tls_cert);
  if (hems == NULL) {
    printf("Failed to open heat pump EEBUS service!\n");
    return -1;
  }

  HemsRegisterRemoteSki(hems, remote_ski);

  // Register any additional remote SKIs passed as --remote <ski> pairs
  for (int i = extra_start; i + 1 < argc; i += 2) {
    if (strcmp(argv[i], "--remote") == 0) {
      HemsRegisterRemoteSki(hems, argv[i + 1]);
    }
  }

  MainLoop();

  HemsClose(hems);

  return 0;
}
