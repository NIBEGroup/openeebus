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
 */

#include "examples/common/demo_options.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "src/common/array_util.h"

typedef struct OptionSpec OptionSpec;

struct OptionSpec {
  /** The name on the command line */
  const char* name;
  /** Where the value goes; NULL as long as the option is not given */
  const char** value;
  bool (*is_valid)(const char* value);
  /** What a valid value is, for the message about an invalid one */
  const char* hint;
};

static bool IsValidRole(const char* role);
static bool IsValidSerial(const char* serial);
static const OptionSpec* FindSpec(const OptionSpec* specs, size_t num_specs, const char* name);
static bool ParseOptions(int argc, char** argv, int first, DemoOptions* options);

bool DemoOptionsParse(int argc, char** argv, int first, DemoOptions* options) {
  if ((argv == NULL) || (options == NULL)) {
    return false;
  }

  options->role   = NULL;
  options->serial = NULL;

  const bool is_ok = ParseOptions(argc, argv, first, options);

  // The defaults for what is not given, also if the parsing failed
  if (options->role == NULL) {
    options->role = DEMO_DEFAULT_ROLE;
  }

  if (options->serial == NULL) {
    options->serial = DEMO_DEFAULT_SERIAL;
  }

  return is_ok;
}

void DemoOptionsPrintUsage(void) {
  printf("Options:\n");
  printf("  --role <client|server|auto>  SHIP role (default: %s)\n", DEMO_DEFAULT_ROLE);
  printf(
      "  --serial <serial number>     serial number of the device, a part of its address (default: %s)\n",
      DEMO_DEFAULT_SERIAL
  );
}

bool IsValidRole(const char* role) {
  return (strcmp(role, "client") == 0) || (strcmp(role, "server") == 0) || (strcmp(role, "auto") == 0);
}

// The serial number is a part of the SPINE device address and of the mDNS names: keep out what could break them
bool IsValidSerial(const char* serial) {
  const size_t len = strlen(serial);
  if ((len == 0) || (len > DEMO_SERIAL_MAX_LEN)) {
    return false;
  }

  for (size_t i = 0; i < len; ++i) {
    const unsigned char c = (unsigned char)serial[i];
    if (!isalnum(c) && (c != '-') && (c != '_')) {
      return false;
    }
  }

  return true;
}

const OptionSpec* FindSpec(const OptionSpec* specs, size_t num_specs, const char* name) {
  for (size_t i = 0; i < num_specs; ++i) {
    if (strcmp(name, specs[i].name) == 0) {
      return &specs[i];
    }
  }

  return NULL;
}

// Sets the options that are given and leaves the others NULL, so that a NULL option is one that is not given yet
bool ParseOptions(int argc, char** argv, int first, DemoOptions* options) {
  const OptionSpec specs[] = {
      {  "--role",   &options->role,   IsValidRole,                                       "client, server or auto"},
      {"--serial", &options->serial, IsValidSerial, "1 to " DEMO_SERIAL_MAX_LEN_STR " letters, digits, '-' or '_'"},
  };

  for (int i = first; i < argc; i += 2) {
    const char* const name = argv[i];

    const OptionSpec* const spec = FindSpec(specs, ARRAY_SIZE(specs), name);
    if (spec == NULL) {
      printf("Unknown option: %s\n", name);
      return false;
    }

    if (i + 1 >= argc) {
      printf("Option %s needs a value\n", name);
      return false;
    }

    if (*spec->value != NULL) {
      printf("Option %s given twice\n", name);
      return false;
    }

    const char* const value = argv[i + 1];
    if (!spec->is_valid(value)) {
      printf("Invalid value of %s: %s (%s)\n", name, value, spec->hint);
      return false;
    }

    *spec->value = value;
  }

  return true;
}
