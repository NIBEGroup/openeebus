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
 * @brief Optional command line options shared by the demo applications
 *
 * The demos take <port> <remote_ski> <cert> <pkey> and then any of these options, in any order:
 *
 *   --role <client|server|auto>   SHIP role (default: auto)
 *   --serial <serial number>      serial number of the device, a part of its SPINE device address and of its
 *                                 identifiers (default: 123456789)
 */

#ifndef EXAMPLES_COMMON_DEMO_OPTIONS_H_
#define EXAMPLES_COMMON_DEMO_OPTIONS_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

#define DEMO_DEFAULT_ROLE "auto"
#define DEMO_DEFAULT_SERIAL "123456789"

/** Longest serial number accepted, so that the identifiers made of it stay short */
#define DEMO_SERIAL_MAX_LEN 32
#define DEMO_SERIAL_MAX_LEN_STR "32"

typedef struct DemoOptions DemoOptions;

struct DemoOptions {
  /** "client", "server" or "auto"; points into argv or to the default */
  const char* role;
  /** Letters, digits, '-' and '_' only; points into argv or to the default */
  const char* serial;
};

/**
 * @brief Parse the options in argv[first] ... argv[argc - 1]
 *
 * Every option is a name followed by its value. An unknown option, a missing or an invalid value and an option given
 * twice make the parsing fail, so that a mistyped command line is never ignored silently.
 *
 * @param argc Number of the command line arguments
 * @param argv The command line arguments
 * @param first Index of the first option in argv
 * @param options Receives the options, the defaults for those not given. Filled also on failure.
 * @return true if all the options are valid, otherwise false, after printing what is wrong
 */
bool DemoOptionsParse(int argc, char** argv, int first, DemoOptions* options);

/** Print the lines that describe the options, for the usage text of the demos */
void DemoOptionsPrintUsage(void);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // EXAMPLES_COMMON_DEMO_OPTIONS_H_
