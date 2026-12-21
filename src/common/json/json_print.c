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
 * @brief Lightweight JSON printing utilities implementation.
 */

#include "src/common/json/json_print.h"

#include <string.h>

static char JsonEscapeChar(char c) {
  switch (c) {
    case '"': return '"';
    case '\\': return '\\';
    case '\n': return 'n';
    case '\r': return 'r';
    case '\t': return 't';
    case '\b': return 'b';
    case '\f': return 'f';
    default: return 0;
  }
}

size_t JsonPrintString(const char* s, char* buf, size_t buf_size) {
  size_t len    = 2;  // Opening and closing quotes
  const char* p = s;

  while (*p) {
    const char esc = JsonEscapeChar(*p);
    if (esc) {
      len += 2;
    } else if ((unsigned char)*p <= 0x1F) {
      len += 6;  // \u00XX
    } else {
      len += 1;
    }

    p++;
  }

  if (buf && len <= buf_size) {
    static const char hex[] = "0123456789abcdef";
    size_t pos              = 0;
    buf[pos++]              = '"';

    p = s;
    while (*p) {
      const char esc = JsonEscapeChar(*p);
      if (esc) {
        buf[pos++] = '\\';
        buf[pos++] = esc;
      } else if ((unsigned char)*p <= 0x1F) {
        buf[pos++] = '\\';
        buf[pos++] = 'u';
        buf[pos++] = '0';
        buf[pos++] = '0';
        buf[pos++] = hex[(unsigned char)*p >> 4];
        buf[pos++] = hex[(unsigned char)*p & 0x0F];
      } else {
        buf[pos++] = *p;
      }

      p++;
    }

    buf[pos] = '"';
  }

  return len;
}

size_t JsonPrintChar(char* buf, size_t pos, size_t buf_size, char c) {
  if ((buf != NULL) && (pos < buf_size)) {
    buf[pos] = c;
  }

  return pos + 1;
}

size_t JsonPrintQuotedLiteral(const char* s, char* buf, size_t buf_size) {
  const size_t s_len = strlen(s);
  const size_t total = 2 + s_len;
  if (buf && total <= buf_size) {
    buf[0] = '"';
    memcpy(buf + 1, s, s_len);
    buf[1 + s_len] = '"';
  }

  return total;
}
