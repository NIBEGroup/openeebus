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
 * @brief EEEBUS Data Choice implementation
 */

#include <stdbool.h>
#include <string.h>

#include "src/common/api/eebus_data_interface.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_assert.h"
#include "src/common/eebus_data/eebus_data_base.h"
#include "src/common/eebus_data/eebus_data_choice.h"
#include "src/common/eebus_data/eebus_data_util.h"
#include "src/common/eebus_errors.h"
#include "src/common/json/json_parse.h"
#include "src/common/json/json_print.h"

// The element that stands for a type id that a table with EEBUS_DATA_CHOICE_END() does not have: the data is ignored.
static const EebusDataCfg kUnsupportedElementCfg = EEBUS_DATA_STUB("");

const EebusDataCfg* EebusDataChoiceGetElement(const EebusDataCfg* choice_cfg, int32_t type_id) {
  if ((choice_cfg == NULL) || (type_id < 0)) {
    return NULL;
  }

  const size_t size        = EebusDataGetCfgSize(choice_cfg);
  const uint8_t* const ids = (const uint8_t*)choice_cfg[size].metadata;
  if (ids == NULL) {
    return ((size_t)type_id < size) ? &choice_cfg[type_id] : NULL;
  }

  for (size_t i = 0; i < size; ++i) {
    if (ids[i] == type_id) {
      return &choice_cfg[i];
    }
  }

  return &kUnsupportedElementCfg;
}

static void* CreateEmpty(const EebusDataCfg* cfg, void* base_addr);
static EebusError ChoiceParseJson(const EebusDataCfg* cfg, void* base_addr, const char* s, bool is_root);
static bool
Compare(const EebusDataCfg* a_cfg, const void* a_base_addr, const EebusDataCfg* b_cfg, const void* b_base_addr);
static bool IsNull(const EebusDataCfg* cfg, const void* base_addr);
static bool IsEmpty(const EebusDataCfg* cfg, const void* base_addr);
static bool HasIdentifiers(const EebusDataCfg* cfg, const void* base_addr);
static bool SelectorsMatch(
    const EebusDataCfg* cfg,
    const void* base_addr,
    const EebusDataCfg* selectors_cfg,
    const void* selectors_base_addr
);
static bool IdentifiersMatch(const EebusDataCfg* cfg, const void* base_addr, const void* src_base_addr);
static EebusError ReadElements(
    const EebusDataCfg* cfg,
    const void* base_addr,
    void* dst_base_addr,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
);
static EebusError Write(const EebusDataCfg* cfg, void* base_addr, const void* src_base_addr);
static void DeleteElements(
    const EebusDataCfg* cfg,
    void* base_addr,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
);
static void Delete(const EebusDataCfg* cfg, void* base_addr);
static size_t ChoicePrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size);

const EebusDataInterface eebus_data_choice_methods = {
    .create_empty      = CreateEmpty,
    .parse             = EebusDataBaseParse,
    .parse_json_item   = EebusDataBaseParseJsonItem,
    .parse_json        = ChoiceParseJson,
    .print_unformatted = EebusDataBasePrintUnformatted,
    .print_json_item   = ChoicePrintJsonItem,
    .copy              = EebusDataBaseCopy,
    .copy_matching     = EebusDataBaseCopyMatching,
    .compare           = Compare,
    .is_null           = IsNull,
    .is_empty          = IsEmpty,
    .has_identifiers   = HasIdentifiers,
    .selectors_match   = SelectorsMatch,
    .identifiers_match = IdentifiersMatch,
    .read_elements     = ReadElements,
    .write             = Write,
    .write_elements    = EebusDataBaseWriteElements,
    .write_partial     = EebusDataBaseWritePartial,
    .delete_elements   = DeleteElements,
    .delete_partial    = EebusDataBaseDeletePartial,
    .delete_           = Delete,
};

static size_t ChoicePrintJsonItem(const EebusDataCfg* cfg, const void* base_addr, char* s, size_t s_size) {
  void** const buf = (void**)((uint8_t*)base_addr + cfg->offset);
  if (*buf == NULL) {
    return 0;
  }

  const int32_t* const type_id         = (const int32_t*)((const uint8_t*)base_addr + cfg->type_id_offset);
  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;
  const EebusDataCfg* const chosen     = EebusDataChoiceGetElement(choice_cfg, *type_id);
  if (chosen == NULL) {
    return 0;
  }

  size_t pos = 0;

  const size_t key_rem = ((s != NULL) && (pos < s_size)) ? s_size - pos : 0;
  pos += JsonPrintQuotedLiteral(chosen->name, s != NULL ? s + pos : NULL, key_rem);
  pos = JsonPrintChar(s, pos, s_size, ':');

  const size_t val_rem = ((s != NULL) && (pos < s_size)) ? s_size - pos : 0;
  pos += EEBUS_DATA_PRINT_JSON_ITEM(chosen, buf, s != NULL ? s + pos : NULL, val_rem);
  return pos;
}

EebusError ChoiceParseJson(const EebusDataCfg* cfg, void* base_addr, const char* s, bool is_root) {
  UNUSED(is_root);

  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;

  void** const data      = (void**)((uint8_t*)base_addr + cfg->offset);
  int32_t* const type_id = (int32_t*)((uint8_t*)base_addr + cfg->type_id_offset);

  for (size_t i = 0; choice_cfg[i].name != NULL; ++i) {
    const char* value_start = NULL;
    const EebusError ret    = JsonParseFindKey(s, choice_cfg[i].name, &value_start);
    if (ret != kEebusErrorOk) {
      return ret;
    }

    if (value_start != NULL) {
      const uint8_t* const ids = (const uint8_t*)choice_cfg[EebusDataGetCfgSize(choice_cfg)].metadata;
      *type_id                 = (ids != NULL) ? (int32_t)ids[i] : (int32_t)i;
      const char* end          = NULL;
      return EEBUS_DATA_PARSE_JSON_ITEM(&choice_cfg[i], (void*)data, value_start, &end);
    }
  }

  return kEebusErrorOk;
}

void* CreateEmpty(const EebusDataCfg* cfg, void* base_addr) {
  UNUSED(cfg);
  UNUSED(base_addr);

  EEBUS_ASSERT_ALWAYS();
  return NULL;
}

bool Compare(const EebusDataCfg* a_cfg, const void* a_base_addr, const EebusDataCfg* b_cfg, const void* b_base_addr) {
  if (!EEBUS_DATA_TYPE_EQ(a_cfg, b_cfg)) {
    return false;
  }

  const EebusDataCfg* const a_choice_cfg = (const EebusDataCfg*)a_cfg->metadata;
  const EebusDataCfg* const b_choice_cfg = (const EebusDataCfg*)b_cfg->metadata;

  const int32_t* const a_type_id = (const int32_t*)((const uint8_t*)a_base_addr + a_cfg->type_id_offset);
  const int32_t* const b_type_id = (const int32_t*)((const uint8_t*)b_base_addr + b_cfg->type_id_offset);

  const EebusDataCfg* const a_element_cfg = EebusDataChoiceGetElement(a_choice_cfg, *a_type_id);
  const EebusDataCfg* const b_element_cfg = EebusDataChoiceGetElement(b_choice_cfg, *b_type_id);
  if ((a_element_cfg == NULL) || (b_element_cfg == NULL)) {
    EEBUS_ASSERT_ALWAYS();
    return false;
  }

  const void* const a_buf = (const uint8_t*)a_base_addr + a_cfg->offset;
  const void* const b_buf = (const uint8_t*)b_base_addr + b_cfg->offset;
  return EEBUS_DATA_COMPARE(a_element_cfg, a_buf, b_element_cfg, b_buf);
}

bool IsNull(const EebusDataCfg* cfg, const void* base_addr) {
  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;

  const int32_t* const type_id = (const int32_t*)((const uint8_t*)base_addr + cfg->type_id_offset);

  const EebusDataCfg* const element_cfg = EebusDataChoiceGetElement(choice_cfg, *type_id);
  if (element_cfg == NULL) {
    EEBUS_ASSERT_ALWAYS();
    return false;
  }

  return EEBUS_DATA_IS_NULL(element_cfg, (const uint8_t*)base_addr + cfg->offset);
}

bool IsEmpty(const EebusDataCfg* cfg, const void* base_addr) {
  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;

  const int32_t* const type_id = (const int32_t*)((const uint8_t*)base_addr + cfg->type_id_offset);

  const EebusDataCfg* const element_cfg = EebusDataChoiceGetElement(choice_cfg, *type_id);
  if (element_cfg == NULL) {
    EEBUS_ASSERT_ALWAYS();
    return false;
  }

  return EEBUS_DATA_IS_EMPTY(element_cfg, (const uint8_t*)base_addr + cfg->offset);
}

bool HasIdentifiers(const EebusDataCfg* cfg, const void* base_addr) {
  UNUSED(cfg);
  UNUSED(base_addr);

  EEBUS_ASSERT_ALWAYS();
  return false;
}

bool SelectorsMatch(
    const EebusDataCfg* cfg,
    const void* base_addr,
    const EebusDataCfg* selectors_cfg,
    const void* selectors_base_addr
) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(selectors_cfg);
  UNUSED(selectors_base_addr);

  EEBUS_ASSERT_ALWAYS();
  return false;
}

bool IdentifiersMatch(const EebusDataCfg* cfg, const void* base_addr, const void* src_base_addr) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(src_base_addr);

  EEBUS_ASSERT_ALWAYS();
  return false;
}

EebusError ReadElements(
    const EebusDataCfg* cfg,
    const void* base_addr,
    void* dst_base_addr,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(dst_base_addr);
  UNUSED(elements_cfg);
  UNUSED(elements_base_addr);

  EEBUS_ASSERT_ALWAYS();
  return kEebusErrorOther;
}

EebusError Write(const EebusDataCfg* cfg, void* base_addr, const void* src_base_addr) {
  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;

  const int32_t* const src_type_id = (const int32_t*)((const uint8_t*)src_base_addr + cfg->type_id_offset);
  int32_t* const type_id           = (int32_t*)((uint8_t*)base_addr + cfg->type_id_offset);

  const EebusDataCfg* const element_cfg = EebusDataChoiceGetElement(choice_cfg, *src_type_id);
  if (element_cfg == NULL) {
    EEBUS_ASSERT_ALWAYS();
    return kEebusErrorInputArgument;
  }

  *type_id = *src_type_id;
  EEBUS_DATA_WRITE(element_cfg, (uint8_t*)base_addr + cfg->offset, (const uint8_t*)src_base_addr + cfg->offset);
  return kEebusErrorOk;
}

void DeleteElements(
    const EebusDataCfg* cfg,
    void* base_addr,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(elements_cfg);
  UNUSED(elements_base_addr);

  EEBUS_ASSERT_ALWAYS();
}

void Delete(const EebusDataCfg* cfg, void* base_addr) {
  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;
  const int32_t* const choice_type_id  = (const int32_t*)((const uint8_t*)base_addr + cfg->type_id_offset);

  const EebusDataCfg* const element_cfg = EebusDataChoiceGetElement(choice_cfg, *choice_type_id);
  if (element_cfg == NULL) {
    EEBUS_ASSERT_ALWAYS();
    return;
  }

  EEBUS_DATA_DELETE(element_cfg, (uint8_t*)base_addr + cfg->offset);
}
