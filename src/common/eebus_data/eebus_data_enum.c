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
 * @brief EEEBUS Data implementation
 */

#include "src/common/eebus_data/eebus_data_enum.h"

#include <stdbool.h>
#include <string.h>

#include "src/common/api/eebus_data_interface.h"
#include "src/common/eebus_assert.h"
#include "src/common/eebus_data/eebus_data_simple.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/json/json_parse.h"
#include "src/common/json/json_print.h"

static EebusError EnumParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end);
static size_t EnumPrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size);

const EebusDataInterface eebus_data_enum_methods = {
    .create_empty      = EebusDataBaseCreateEmpty,
    .parse             = EebusDataBaseParse,
    .parse_json_item   = EnumParseJsonItem,
    .parse_json        = EebusDataBaseParseJson,
    .print_unformatted = EebusDataBasePrintUnformatted,
    .print_json_item   = EnumPrintJsonItem,
    .copy              = EebusDataBaseCopy,
    .copy_matching     = EebusDataBaseCopyMatching,
    .compare           = EebusDataSimpleCompare,
    .is_null           = EebusDataSimpleIsNull,
    .is_empty          = EebusDataSimpleIsEmpty,
    .has_identifiers   = EebusDataBaseHasIdentifiers,
    .selectors_match   = EebusDataBaseSelectorsMatch,
    .identifiers_match = EebusDataBaseIdentifiersMatch,
    .read_elements     = EebusDataSimpleReadElements,
    .write             = EebusDataSimpleWrite,
    .write_elements    = EebusDataBaseWriteElements,
    .write_partial     = EebusDataBaseWritePartial,
    .delete_elements   = EebusDataSimpleDeleteElements,
    .delete_partial    = EebusDataBaseDeletePartial,
    .delete_           = EebusDataSimpleDelete,
};

EebusError EnumParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end) {
  s = JsonParseSkipWhitespace(s);

  char* const str = JsonParseString(s, end);
  if (str == NULL) {
    return kEebusErrorParse;
  }

  const EnumMapping* const lut = (const EnumMapping*)cfg->metadata;
  for (size_t i = 0; lut[i].name != NULL; ++i) {
    if (!strcmp(lut[i].name, str)) {
      EEBUS_FREE(str);
      int32_t* const buf = (int32_t*)EEBUS_DATA_CREATE_EMPTY(cfg, base_addr);
      if (buf == NULL) {
        return kEebusErrorMemory;
      }

      *buf = lut[i].value;
      return kEebusErrorOk;
    }
  }

  EEBUS_FREE(str);
  // Unknown enum value — treat as absent (forward-compatible)
  void** const buf = (void**)((uint8_t*)base_addr + cfg->offset);

  *buf = NULL;
  return kEebusErrorOk;
}

size_t EnumPrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size) {
  const int32_t** const buf = (const int32_t**)((const uint8_t*)base_addr + cfg->offset);
  if (*buf == NULL) {
    return 0;
  }

  const EnumMapping* const lut = (const EnumMapping*)cfg->metadata;
  for (size_t i = 0; lut[i].name != NULL; ++i) {
    if (lut[i].value == **buf) {
      return JsonPrintQuotedLiteral(lut[i].name, s, s_size);
    }
  }

  return 0;
}
