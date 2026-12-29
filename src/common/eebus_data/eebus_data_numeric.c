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
 * @brief EEEBUS Data Numeric implementation
 */

#include "src/common/eebus_data/eebus_data_numeric.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "src/common/api/eebus_data_interface.h"
#include "src/common/eebus_data/eebus_data_simple.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/json/json_parse.h"

#define JSON_NUM_CONV_DECL_IMPL(name, type, print_fmt, print_cast, range_min, range_max)        \
  EebusError Int64ToNum##type(int64_t n, void* buf, size_t buf_size) {                          \
    if (buf_size != sizeof(type)) {                                                             \
      return kEebusErrorInputArgument;                                                          \
    }                                                                                           \
                                                                                                \
    if ((n < (range_min)) || (n > (range_max))) {                                               \
      return kEebusErrorParse;                                                                  \
    }                                                                                           \
                                                                                                \
    *(type*)buf = (type)n;                                                                      \
    return kEebusErrorOk;                                                                       \
  }                                                                                             \
                                                                                                \
  size_t PrintNum##type(const void* buf, size_t buf_size, char* out, size_t out_size) {         \
    if (buf_size != sizeof(type)) {                                                             \
      return 0;                                                                                 \
    }                                                                                           \
                                                                                                \
    if (!out) {                                                                                 \
      return (size_t)snprintf(NULL, 0, "%" print_fmt, (print_cast)(*(const type*)buf));         \
    }                                                                                           \
                                                                                                \
    const size_t n = (size_t)snprintf(NULL, 0, "%" print_fmt, (print_cast)(*(const type*)buf)); \
    if (n < out_size) {                                                                         \
      sprintf(out, "%" print_fmt, (print_cast)(*(const type*)buf));                             \
    }                                                                                           \
                                                                                                \
    return n;                                                                                   \
  }                                                                                             \
                                                                                                \
  const JsonNumConvInterface name = {                                                           \
      .int64_to_num = Int64ToNum##type,                                                         \
      .print_num    = PrintNum##type,                                                           \
  }

#define JSON_NUM_CONV_DECL(name, type, type_min, type_max) \
  JSON_NUM_CONV_DECL_IMPL(name, type, PRId64, int64_t, (int64_t)(type_min), (int64_t)(type_max))
#define JSON_NUM_CONV_DECL_UNSIGNED(name, type, type_max) \
  JSON_NUM_CONV_DECL_IMPL(name, type, PRIu64, uint64_t, (int64_t)0, (int64_t)(type_max))

JSON_NUM_CONV_DECL_UNSIGNED(json_num_conv_uint8, uint8_t, UINT8_MAX);
JSON_NUM_CONV_DECL_UNSIGNED(json_num_conv_uint16, uint16_t, UINT16_MAX);
JSON_NUM_CONV_DECL_UNSIGNED(json_num_conv_uint32, uint32_t, UINT32_MAX);
JSON_NUM_CONV_DECL_UNSIGNED(json_num_conv_uint64, uint64_t, INT64_MAX);

JSON_NUM_CONV_DECL(json_num_conv_int8, int8_t, INT8_MIN, INT8_MAX);
JSON_NUM_CONV_DECL(json_num_conv_int16, int16_t, INT16_MIN, INT16_MAX);
JSON_NUM_CONV_DECL(json_num_conv_int32, int32_t, INT32_MIN, INT32_MAX);
JSON_NUM_CONV_DECL(json_num_conv_int64, int64_t, INT64_MIN, INT64_MAX);

static EebusError NumericParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end);
static size_t NumericPrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size);

const EebusDataInterface eebus_data_numeric_methods = {
    .create_empty      = EebusDataBaseCreateEmpty,
    .parse             = EebusDataBaseParse,
    .parse_json_item   = NumericParseJsonItem,
    .parse_json        = EebusDataBaseParseJson,
    .print_unformatted = EebusDataBasePrintUnformatted,
    .print_json_item   = NumericPrintJsonItem,
    .copy              = EebusDataBaseCopy,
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

EebusError NumericParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end) {
  const char* ps = JsonParseSkipWhitespace(s);

  // Accept optional single-element array wrapper: [ <number> ]
  bool wrapped = (*ps == '[');
  if (wrapped) {
    ps = JsonParseSkipWhitespace(ps + 1);
  }

  int64_t n = 0;

  const EebusError ret = JsonParseInteger(ps, end, &n);
  if (ret != kEebusErrorOk) {
    return ret;
  }

  if (wrapped) {
    const char* const p = JsonParseSkipWhitespace(*end);
    if (*p != ']') {
      return kEebusErrorParse;
    }

    *end = p + 1;
  }

  void* const buf = EEBUS_DATA_CREATE_EMPTY(cfg, base_addr);
  if (buf == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  const JsonNumConvInterface* const conv = (const JsonNumConvInterface*)cfg->metadata;
  return conv->int64_to_num(n, buf, cfg->size);
}

size_t NumericPrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size) {
  const void** const buf = (const void**)((const uint8_t*)base_addr + cfg->offset);
  if (*buf == NULL) {
    return 0;
  }

  const JsonNumConvInterface* const conv = (const JsonNumConvInterface*)cfg->metadata;
  return conv->print_num(*buf, cfg->size, s, s_size);
}
