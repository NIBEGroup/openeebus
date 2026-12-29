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
 * @brief mDNS entry implementation
 * MdnsEntryParseTxtRecord() receives txt record that has format as following:
 *
 *   0                                 ....                   txt_record_size - 1
 * ______________________________________________________________________________
 * | l0 | key0=val0 | l1 | key1=val1 | ... | li | keyi=vali | ...               |
 * ------------------------------------------------------------------------------
 *
 * Where:
 *   l0, l1, li - length of record
 *   key0, key1, keyi - keys
 *   val0, val1, vali - values
 * E.g., txt record having a txvers and path specified:
 *
 * txt_record      = "\011txtvers=1\013path=/ship/"
 * txt_record_size = strlen(txt_record) = 20
 *
 * l0   = strlen("txtvers=1") = 011 octal = 9 decimal
 * key0 = "txtvers"
 * val0 = "1"
 *
 * l1   = strlen("path=/ship/") = 013 octal = 11 decimal
 * key1 = "path"
 * val1 = "/ship/"
 *
 * Note: in practice txt record like this is incomplete as doesn't contain all
 * of the mandatory fields. Applicable for format example only
 */

#include "src/ship/api/mdns_entry.h"

#include <stdint.h>

#include "src/common/array_util.h"
#include "src/common/debug.h"
#include "src/common/eebus_assert.h"
#include "src/common/eebus_errors.h"
#include "src/common/string_util.h"
#include "src/common/struct_util.h"

/** Set MDNS_ENTRY_DEBUG 1 to enable debug prints */
#ifndef MDNS_ENTRY_DEBUG
#define MDNS_ENTRY_DEBUG 0
#endif

/** mDNS Entry debug printf(), enabled whith MDNS_DEBUG = 1 */
#if MDNS_ENTRY_DEBUG
#define MDNS_ENTRY_DEBUG_PRINTF(fmt, ...) DebugPrintf(fmt, ##__VA_ARGS__)
#else
#define MDNS_ENTRY_DEBUG_PRINTF(fmt, ...)
#endif  // MDNS_ENTRY_DEBUG

typedef struct {
  const char* key;
  size_t offset;
} MdnsEntryMapping;

#define MDNS_ENTRY_FIELD_OFFSET(field) STRUCT_MEMBER_OFFSET(MdnsEntry, field)
#define MDNS_ENTRY_MAPPING(key, field) {key, MDNS_ENTRY_FIELD_OFFSET(field)}

static void MdnsEntryConstruct(MdnsEntry* entry, const char* name, const char* domain, uint32_t iface);

void MdnsEntryConstruct(MdnsEntry* entry, const char* name, const char* domain, uint32_t iface) {
  // Service location fields
  entry->name    = StringCopy(name);
  entry->host    = NULL;
  entry->address = NULL;
  entry->domain  = StringCopy(domain);
  entry->port    = 0;
  entry->iface   = iface;

  // SHIP TXT Record fields
  entry->txtvers = NULL;
  entry->id      = NULL;
  entry->path    = NULL;
  entry->ski     = NULL;
  entry->reg     = NULL;
  entry->brand   = NULL;
  entry->type    = NULL;
  entry->model   = NULL;
}

MdnsEntry* MdnsEntryCreate(const char* name, const char* domain, uint32_t iface) {
  MdnsEntry* new_entry = (MdnsEntry*)EEBUS_MALLOC(sizeof(MdnsEntry));
  if (new_entry == NULL) {
    return NULL;
  }

  MdnsEntryConstruct(new_entry, name, domain, iface);

  return new_entry;
}

void MdnsEntryDestruct(MdnsEntry* entry) {
  // Service location fields
  StringDelete((char*)entry->name);
  entry->name = NULL;
  StringDelete((char*)entry->host);
  entry->host = NULL;
  StringDelete((char*)entry->address);
  entry->address = NULL;
  StringDelete((char*)entry->domain);
  entry->domain = NULL;

  // SHIP TXT Record fields
  StringDelete((char*)entry->txtvers);
  entry->txtvers = NULL;
  StringDelete((char*)entry->id);
  entry->id = NULL;
  StringDelete((char*)entry->path);
  entry->path = NULL;
  StringDelete((char*)entry->ski);
  entry->ski = NULL;
  StringDelete((char*)entry->reg);
  entry->reg = NULL;
  StringDelete((char*)entry->brand);
  entry->brand = NULL;
  StringDelete((char*)entry->type);
  entry->type = NULL;
  StringDelete((char*)entry->model);
  entry->model = NULL;
}

void MdnsEntryDeallocator(void* p) {
  MdnsEntryDelete((MdnsEntry*)p);
}

MdnsEntry* MdnsEntryCopy(const MdnsEntry* src) {
  if (src == NULL) {
    return NULL;
  }

  MdnsEntry* new_entry = (MdnsEntry*)EEBUS_MALLOC(sizeof(MdnsEntry));
  if (new_entry == NULL) {
    return NULL;
  }

  // Service location fields
  new_entry->name    = StringCopy(src->name);
  new_entry->host    = StringCopy(src->host);
  new_entry->address = StringCopy(src->address);
  new_entry->domain  = StringCopy(src->domain);
  new_entry->port    = src->port;
  new_entry->iface   = src->iface;

  // SHIP TXT Record fields
  new_entry->txtvers = StringCopy(src->txtvers);
  new_entry->id      = StringCopy(src->id);
  new_entry->path    = StringCopy(src->path);
  new_entry->ski     = StringCopy(src->ski);
  new_entry->reg     = StringCopy(src->reg);
  new_entry->brand   = StringCopy(src->brand);
  new_entry->type    = StringCopy(src->type);
  new_entry->model   = StringCopy(src->model);

  return new_entry;
}

static const MdnsEntryMapping mdns_entry_lut[] = {
    MDNS_ENTRY_MAPPING("txtvers", txtvers),
    MDNS_ENTRY_MAPPING("id", id),
    MDNS_ENTRY_MAPPING("path", path),
    MDNS_ENTRY_MAPPING("ski", ski),
    MDNS_ENTRY_MAPPING("register", reg),
    MDNS_ENTRY_MAPPING("brand", brand),
    MDNS_ENTRY_MAPPING("type", type),
    MDNS_ENTRY_MAPPING("model", model),
};

// Returns the entry of mdns_entry_lut[] having exactly the given key, or NULL if there is none
static const MdnsEntryMapping* FindMapping(const char* key_ptr, size_t key_len) {
  for (size_t i = 0; i < ARRAY_SIZE(mdns_entry_lut); ++i) {
    // The whole key has to match: a prefix of a known key (e.g. "i" of "id") is not that key
    if ((strlen(mdns_entry_lut[i].key) == key_len) && !strncmp(mdns_entry_lut[i].key, key_ptr, key_len)) {
      return &mdns_entry_lut[i];
    }
  }

  return NULL;
}

// The state of a txt record has a slot for every key of the table
EEBUS_STATIC_ASSERT(
    ARRAY_SIZE(mdns_entry_lut) == MDNS_ENTRY_TXT_KEYS_NUM,
    "MdnsEntryTxtRecordState needs a slot per key"
);

EebusError MdnsEntryTxtRecordAdd(
    MdnsEntryTxtRecordState* state,
    const char* key_ptr,
    size_t key_len,
    const char* value_ptr,
    size_t value_len
) {
  if (state == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  if ((key_ptr == NULL) || (key_len == 0) || (value_ptr == NULL) || (value_len == 0)) {
    return kEebusErrorParse;
  }

  const MdnsEntryMapping* const mapping = FindMapping(key_ptr, key_len);
  if (mapping == NULL) {
    return kEebusErrorParse;
  }

  const size_t idx   = (size_t)(mapping - mdns_entry_lut);
  const uint32_t bit = (uint32_t)1 << idx;
  if ((state->seen_keys & bit) != 0) {
    // If a key occurs more than once in a record, only its first occurrence is used (RFC 6763, 6.4)
    MDNS_ENTRY_DEBUG_PRINTF("%s, Warning! Skipping duplicate key: %.*s\n", __func__, (int)key_len, key_ptr);
    return kEebusErrorOk;
  }

  char* const copy = StringNCopy(value_ptr, value_len);
  if (copy == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  // The key is taken only once its value is stored, so a failed attempt does not hide the next occurrence
  state->pending[idx] = copy;
  state->seen_keys |= bit;
  return kEebusErrorOk;
}

void MdnsEntryTxtRecordCommit(MdnsEntry* entry, MdnsEntryTxtRecordState* state) {
  for (size_t i = 0; i < ARRAY_SIZE(mdns_entry_lut); ++i) {
    if (state->pending[i] == NULL) {
      continue;
    }

    const char** const value = (const char**)((const uint8_t*)entry + mdns_entry_lut[i].offset);

    StringDelete((char*)*value);
    *value            = state->pending[i];
    state->pending[i] = NULL;
  }

  state->seen_keys = 0;
}

void MdnsEntryTxtRecordDiscard(MdnsEntryTxtRecordState* state) {
  for (size_t i = 0; i < ARRAY_SIZE(mdns_entry_lut); ++i) {
    StringDelete(state->pending[i]);
    state->pending[i] = NULL;
  }

  state->seen_keys = 0;
}

EebusError MdnsEntryParseTxtRecord(MdnsEntry* entry, const char* txt_record, uint16_t txt_record_size) {
  const char* record_ptr = txt_record;
  size_t bytes_left      = txt_record_size;

  MdnsEntryTxtRecordState state = {0};
  EebusError result             = kEebusErrorOk;

  while (bytes_left > 0) {
    const size_t record_len = *(const uint8_t*)record_ptr;
    if (record_len >= bytes_left) {  // The item runs past the end of the record, there is no way to go on
      result = kEebusErrorParse;
      break;
    }

    const char* const key_ptr    = record_ptr + 1;
    const char* const assign_ptr = memchr(key_ptr, '=', record_len);
    if (assign_ptr == NULL) {
      MDNS_ENTRY_DEBUG_PRINTF("%s, Warning! Skipping record: %.*s\n", __func__, (int)record_len, key_ptr);
      bytes_left -= record_len + 1;
      record_ptr += record_len + 1;
      continue;
    }

    const char* const value_ptr = assign_ptr + 1;

    const size_t key_len   = assign_ptr - key_ptr;
    const size_t value_len = record_len - key_len - 1;
    if ((key_len == 0) || (value_len == 0)) {
      // An empty key or value is reported, but the item is skipped like the backends skip it: later items count
      result = kEebusErrorParse;
    } else {
      const EebusError ret = MdnsEntryTxtRecordAdd(&state, key_ptr, key_len, value_ptr, value_len);
      if (ret == kEebusErrorMemoryAllocate) {
        // The record is rejected as a whole: the entry keeps the values it had
        MdnsEntryTxtRecordDiscard(&state);
        return ret;
      }

      if (ret != kEebusErrorOk) {
        MDNS_ENTRY_DEBUG_PRINTF(
            "%s, Warning! Unsupported key: %.*s; value: %.*s\n",
            __func__,
            key_len,
            key_ptr,
            value_len,
            value_ptr
        );
      }
    }

    bytes_left -= record_len + 1;
    record_ptr += record_len + 1;
  }

  // The values collected so far are kept, also when an item of the record was malformed
  MdnsEntryTxtRecordCommit(entry, &state);

  return result;
}

EebusError MdnsEntrySetHost(MdnsEntry* entry, const char* host) {
  // Copy first (host may point into the current value), then release the old one:
  // an entry's host is updated repeatedly while a browse cycle sees its SRV/A records.
  const char* const new_host = StringCopy(host);
  if (new_host == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  StringDelete((char*)entry->host);
  entry->host = new_host;
  return kEebusErrorOk;
}

EebusError MdnsEntrySetAddress(MdnsEntry* entry, const char* address) {
  const char* const new_address = StringCopy(address);
  if ((address != NULL) && (new_address == NULL)) {
    return kEebusErrorMemoryAllocate;
  }

  StringDelete((char*)entry->address);
  entry->address = new_address;
  return kEebusErrorOk;
}

const char* MdnsEntryToUri(const MdnsEntry* entry) {
  const char* const host = entry->host;

  size_t len = host ? strlen(host) : 0;
  if (len == 0) {
    return NULL;
  }

  if (host[len - 1] == '.') {
    --len;
  }

  return StringFmtSprintf("wss://%.*s:%d%s", (int)len, host, entry->port, entry->path);
}

void MdnsEntrySetPort(MdnsEntry* entry, uint16_t port) {
  entry->port = port;
}

bool MdnsEntryIsValid(const MdnsEntry* entry) {
  bool is_valid = true;

  // Check service location
  is_valid = is_valid && !StringIsEmpty(entry->name);
  is_valid = is_valid && !StringIsEmpty(entry->host);
  is_valid = is_valid && (entry->port != 0);

  // Check mandatory SHIP Txt Record related fields
  is_valid = is_valid && !StringIsEmpty(entry->txtvers);
  is_valid = is_valid && !StringIsEmpty(entry->id);
  is_valid = is_valid && !StringIsEmpty(entry->path);
  is_valid = is_valid && !StringIsEmpty(entry->ski);
  is_valid = is_valid && !StringIsEmpty(entry->reg) && (!strcmp(entry->reg, "true") || !strcmp(entry->reg, "false"));

  return is_valid;
}
