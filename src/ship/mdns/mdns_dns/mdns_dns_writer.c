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
 * @brief The writers that are too big to be inlined into every file that builds a packet, see mdns_dns_writer.h
 */

#include "src/ship/mdns/mdns_dns/mdns_dns_writer.h"

size_t Put(uint8_t* buf, size_t buf_size, size_t pos, const void* data, size_t len) {
  if (pos == WRITE_FAILED) {
    return WRITE_FAILED;
  }

  if ((buf != NULL) && (pos + len <= buf_size)) {
    memcpy(buf + pos, data, len);
  }

  return pos + len;
}

size_t PutU16(uint8_t* buf, size_t buf_size, size_t pos, uint16_t value) {
  const uint8_t bytes[2] = {(uint8_t)(value >> 8), (uint8_t)(value & 0xFFu)};
  return Put(buf, buf_size, pos, bytes, sizeof(bytes));
}

size_t PutName(uint8_t* buf, size_t buf_size, size_t pos, const char* name) {
  const char* label_start = name;

  for (;;) {
    const char* const dot  = strchr(label_start, '.');
    const size_t label_len = dot ? (size_t)(dot - label_start) : strlen(label_start);

    if (!MdnsDnsIsLabelLength(label_len)) {
      return WRITE_FAILED;
    }

    pos = PutU8(buf, buf_size, pos, (uint8_t)label_len);
    pos = Put(buf, buf_size, pos, label_start, label_len);

    if ((dot == NULL) || (label_start[label_len + 1] == '\0')) {
      // End of name, or the trailing dot was the last character
      break;
    }

    label_start += label_len + 1u;
  }

  return PutU8(buf, buf_size, pos, 0x00);  // Root label
}
