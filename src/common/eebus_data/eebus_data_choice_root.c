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
 * @brief EEEBUS Data Choice Root implementation
 */

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "src/common/api/eebus_data_interface.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_assert.h"
#include "src/common/eebus_data/eebus_data_base.h"
#include "src/common/eebus_malloc.h"

static void* Parse(const EebusDataCfg* cfg, const char* s);
static char* PrintUnformatted(const EebusDataCfg* cfg, const void* base_addr);
static EebusError ChoiceRootParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end);
static EebusError ChoiceRootParseJson(const EebusDataCfg* cfg, void* base_addr, const char* s, bool is_root);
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
static EebusError WritePartial(
    const EebusDataCfg* cfg,
    void* base_addr,
    const void* src_base_addr,
    const EebusDataCfg* selectors_cfg,
    const void* selectors_base_addr,
    SelectorsMatcher selectors_matcher
);
static void DeleteElements(
    const EebusDataCfg* cfg,
    void* base_addr,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
);
static void DeletePartial(
    const EebusDataCfg* cfg,
    void* base_addr,
    const EebusDataCfg* selectors_cfg,
    const void* selectors_base_addr,
    SelectorsMatcher selectors_matcher,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
);
static void Delete(const EebusDataCfg* cfg, void* base_addr);

const EebusDataInterface eebus_data_choice_root_methods = {
    .create_empty      = EebusDataBaseCreateEmpty,
    .parse             = Parse,
    .parse_json_item   = ChoiceRootParseJsonItem,
    .parse_json        = ChoiceRootParseJson,
    .print_unformatted = PrintUnformatted,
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
    .write_partial     = WritePartial,
    .delete_elements   = DeleteElements,
    .delete_partial    = DeletePartial,
    .delete_           = Delete,
};

void* Parse(const EebusDataCfg* cfg, const char* s) {
  if (s == NULL) {
    return NULL;
  }

  void* const buf = EEBUS_DATA_CREATE_EMPTY(cfg, (void*)&buf);
  if (buf == NULL) {
    return NULL;
  }

  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;

  const EebusError ret = EEBUS_DATA_PARSE_JSON(choice_cfg, buf, s, true);
  if (ret != kEebusErrorOk) {
    EEBUS_DATA_DELETE(cfg, (void*)&buf);
    return NULL;
  }

  return buf;
}

char* PrintUnformatted(const EebusDataCfg* cfg, const void* base_addr) {
  if (base_addr == NULL) {
    return NULL;
  }

  void** const buf = (void**)base_addr;
  if (*buf == NULL) {
    return NULL;
  }

  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;

  const size_t value_len = EEBUS_DATA_PRINT_JSON_ITEM(choice_cfg, *buf, NULL, 0);
  if (value_len == 0) {
    return NULL;
  }

  char* const out = EEBUS_MALLOC(1 + value_len + 1 + 1);
  if (out == NULL) {
    return NULL;
  }

  size_t pos = 0;
  out[pos++] = '{';
  pos += EEBUS_DATA_PRINT_JSON_ITEM(choice_cfg, *buf, out + pos, value_len);
  out[pos++] = '}';
  out[pos]   = '\0';
  return out;
}

bool Compare(const EebusDataCfg* a_cfg, const void* a_base_addr, const EebusDataCfg* b_cfg, const void* b_base_addr) {
  UNUSED(a_cfg);
  UNUSED(a_base_addr);
  UNUSED(b_cfg);
  UNUSED(b_base_addr);

  EEBUS_ASSERT_ALWAYS();
  return false;
}

bool IsNull(const EebusDataCfg* cfg, const void* base_addr) {
  UNUSED(cfg);
  UNUSED(base_addr);

  EEBUS_ASSERT_ALWAYS();
  return false;
}

bool IsEmpty(const EebusDataCfg* cfg, const void* base_addr) {
  UNUSED(cfg);
  UNUSED(base_addr);

  EEBUS_ASSERT_ALWAYS();
  return false;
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
  if ((base_addr == NULL) || (src_base_addr == NULL)) {
    return kEebusErrorInputArgument;
  }

  const void** const src_buf = (const void**)src_base_addr;
  void** const buf           = (void**)base_addr;

  if (*src_buf == NULL) {
    EEBUS_DATA_DELETE(cfg, base_addr);
    return kEebusErrorOk;
  }

  if (*buf == NULL) {
    *buf = EEBUS_DATA_CREATE_EMPTY(cfg, base_addr);
    if (*buf == NULL) {
      return kEebusErrorMemoryAllocate;
    }
  }

  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;
  return EEBUS_DATA_WRITE(choice_cfg, *buf, *src_buf);
}

EebusError WritePartial(
    const EebusDataCfg* cfg,
    void* base_addr,
    const void* src_base_addr,
    const EebusDataCfg* selectors_cfg,
    const void* selectors_base_addr,
    SelectorsMatcher selectors_matcher
) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(src_base_addr);
  UNUSED(selectors_cfg);
  UNUSED(selectors_base_addr);
  UNUSED(selectors_matcher);

  EEBUS_ASSERT_ALWAYS();
  return kEebusErrorOther;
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

void DeletePartial(
    const EebusDataCfg* cfg,
    void* base_addr,
    const EebusDataCfg* selectors_cfg,
    const void* selectors_base_addr,
    SelectorsMatcher selectors_matcher,
    const EebusDataCfg* elements_cfg,
    const void* elements_base_addr
) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(selectors_cfg);
  UNUSED(selectors_base_addr);
  UNUSED(selectors_matcher);
  UNUSED(elements_cfg);
  UNUSED(elements_base_addr);

  EEBUS_ASSERT_ALWAYS();
}

void Delete(const EebusDataCfg* cfg, void* base_addr) {
  void** buf = (void**)base_addr;
  if ((buf == NULL) || (*buf == NULL)) {
    return;
  }

  const EebusDataCfg* const choice_cfg = (const EebusDataCfg*)cfg->metadata;
  EEBUS_DATA_DELETE(choice_cfg, *buf);
  EEBUS_FREE(*buf);
  *buf = NULL;
}

EebusError ChoiceRootParseJsonItem(const EebusDataCfg* cfg, void* base_addr, const char* s, const char** end) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(s);
  UNUSED(end);

  EEBUS_ASSERT_ALWAYS();
  return kEebusErrorOther;
}

EebusError ChoiceRootParseJson(const EebusDataCfg* cfg, void* base_addr, const char* s, bool is_root) {
  UNUSED(cfg);
  UNUSED(base_addr);
  UNUSED(s);
  UNUSED(is_root);

  EEBUS_ASSERT_ALWAYS();
  return kEebusErrorOther;
}
