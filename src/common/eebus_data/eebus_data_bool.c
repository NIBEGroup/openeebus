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
 * @brief EEEBUS Data Bool implementation
 */

#include <stdbool.h>
#include <string.h>

#include "src/common/api/eebus_data_interface.h"
#include "src/common/eebus_assert.h"
#include "src/common/eebus_data/eebus_data_numeric.h"
#include "src/common/eebus_data/eebus_data_simple.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/json/json_parse.h"

static EebusError BoolParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end);
static size_t BoolPrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size);

const EebusDataInterface eebus_data_bool_methods = {
    .create_empty      = EebusDataBaseCreateEmpty,
    .parse             = EebusDataBaseParse,
    .parse_json_item   = BoolParseJsonItem,
    .parse_json        = EebusDataBaseParseJson,
    .print_unformatted = EebusDataBasePrintUnformatted,
    .print_json_item   = BoolPrintJsonItem,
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
    .delete_           = EebusDataSimpleDelete,
    .delete_partial    = EebusDataBaseDeletePartial,
};

EebusError BoolParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end) {
  const char* const ps = JsonParseSkipWhitespace(s);

  bool value           = false;
  const EebusError ret = JsonParseBool(ps, end, &value);
  if (ret != kEebusErrorOk) {
    return ret;
  }

  bool* const buf = (bool*)EEBUS_DATA_CREATE_EMPTY(cfg, base_addr);
  if (buf == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  *buf = value;
  return kEebusErrorOk;
}

size_t BoolPrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size) {
  const bool** const buf = (const bool**)((const uint8_t*)base_addr + cfg->offset);
  if (*buf == NULL) {
    return 0;
  }

  const char* const literal = **buf ? "true" : "false";
  const size_t len          = **buf ? 4u : 5u;
  if ((s != NULL) && (len <= s_size)) {
    memcpy(s, literal, len);
  }

  return len;
}
