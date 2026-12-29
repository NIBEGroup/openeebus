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
 * @brief SHIP data payload EebusData implementation.
 *
 * ShipDataPayload stores a raw JSON value verbatim (as a heap-allocated,
 * null-terminated string). Parsing captures the raw text; printing
 * outputs it unmodified.
 */

#include "src/ship/model/ship_data_payload.h"

#include <stdbool.h>
#include <string.h>

#include "src/common/api/eebus_data_interface.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_assert.h"
#include "src/common/eebus_data/eebus_data_base.h"
#include "src/common/eebus_data/eebus_data_simple.h"
#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/json/json_parse.h"

static void* CreateEmpty(const EebusDataCfg* cfg, void* base_addr);
static EebusError ParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end);
static size_t PrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size);
static bool IsNull(const EebusDataCfg* cfg, const void* base_addr);
static EebusError Write(const EebusDataCfg* cfg, void* base_addr, const void* src_base_addr);
static void DeleteElements(
    const EebusDataCfg* cfg,
    void* base_addr,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
);
static void Delete(const EebusDataCfg* cfg, void* base_addr);

const EebusDataInterface eebus_data_ship_data_payload_methods = {
    .create_empty      = CreateEmpty,
    .parse             = EebusDataBaseParse,
    .parse_json_item   = ParseJsonItem,
    .parse_json        = EebusDataBaseParseJson,
    .print_unformatted = EebusDataBasePrintUnformatted,
    .print_json_item   = PrintJsonItem,
    .copy              = EebusDataBaseCopy,
    .copy_matching     = EebusDataBaseCopyMatching,
    .compare           = EebusDataSimpleCompare,
    .is_null           = IsNull,
    .is_empty          = EebusDataSimpleIsEmpty,
    .has_identifiers   = EebusDataBaseHasIdentifiers,
    .selectors_match   = EebusDataBaseSelectorsMatch,
    .identifiers_match = EebusDataBaseIdentifiersMatch,
    .read_elements     = EebusDataSimpleReadElements,
    .write             = Write,
    .write_elements    = EebusDataBaseWriteElements,
    .write_partial     = EebusDataBaseWritePartial,
    .delete_elements   = DeleteElements,
    .delete_partial    = EebusDataBaseDeletePartial,
    .delete_           = Delete,
};

static void* CreateEmpty(const EebusDataCfg* cfg, void* base_addr) {
  ShipDataPayload** const buf    = (ShipDataPayload**)((uint8_t*)base_addr + cfg->offset);
  ShipDataPayload* const payload = (ShipDataPayload*)EEBUS_MALLOC(sizeof(ShipDataPayload));
  if (payload != NULL) {
    MessageBufferInitWithDeallocator(&payload->datagram_buf, NULL, 0, NULL);
  }

  *buf = payload;
  return payload;
}

static EebusError ParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end) {
  s = JsonParseSkipWhitespace(s);

  // Find and validate the extent of the raw JSON value
  const char* const value_end = JsonParseValidateValue(s);
  if (value_end == NULL) {
    return kEebusErrorParse;
  }

  const size_t value_len = (size_t)(value_end - s);

  ShipDataPayload* const payload = (ShipDataPayload*)EEBUS_MALLOC(sizeof(ShipDataPayload));
  if (payload == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  uint8_t* const data = (uint8_t*)EEBUS_MALLOC(value_len + 1u);
  if (data == NULL) {
    EEBUS_FREE(payload);
    return kEebusErrorMemoryAllocate;
  }

  memcpy(data, s, value_len);
  data[value_len] = '\0';
  MessageBufferInit(&payload->datagram_buf, data, value_len + 1u);

  ShipDataPayload** const buf = (ShipDataPayload**)((uint8_t*)base_addr + cfg->offset);

  *buf = payload;
  *end = value_end;
  return kEebusErrorOk;
}

static size_t PrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size) {
  const ShipDataPayload* const* const buf = (const ShipDataPayload* const*)((const uint8_t*)base_addr + cfg->offset);
  if (*buf == NULL || (*buf)->datagram_buf.data == NULL) {
    return 0;
  }

  const char* const data = (const char*)(*buf)->datagram_buf.data;
  const size_t data_len  = strlen(data);

  if ((s != NULL) && (s_size >= data_len)) {
    memcpy(s, data, data_len);
  }

  return data_len;
}

static bool IsNull(const EebusDataCfg* cfg, const void* base_addr) {
  const void* const* const buf = (const void* const*)((const uint8_t*)base_addr + cfg->offset);

  return *buf == NULL;
}

static EebusError Write(const EebusDataCfg* cfg, void* base_addr, const void* src_base_addr) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(src_base_addr);

  EEBUS_ASSERT_ALWAYS();
  return kEebusErrorNotImplemented;
}

static void DeleteElements(
    const EebusDataCfg* cfg,
    void* base_addr,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
) {
  if (EEBUS_DATA_IS_NULL(elements_cfg, elements_base_addr)) {
    return;
  }

  EEBUS_DATA_DELETE(cfg, base_addr);
}

static void Delete(const EebusDataCfg* cfg, void* base_addr) {
  ShipDataPayload** const buf = (ShipDataPayload**)((uint8_t*)base_addr + cfg->offset);

  ShipDataPayload* const payload = *buf;
  if (payload != NULL) {
    MessageBufferRelease(&payload->datagram_buf);
    EEBUS_FREE(payload);
    *buf = NULL;
  }
}
