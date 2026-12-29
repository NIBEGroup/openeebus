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
 * @brief Utility functions to simplify the json related tests
 */

#ifndef TESTS_SRC_JSON_H_
#define TESTS_SRC_JSON_H_

#include <memory>
#include <string_view>

#include "src/common/eebus_malloc.h"

/**
 * @brief Strip insignificant whitespace from a JSON string.
 * @param s json string to be processed. Use EEBUS_FREE to release it.
 * @return unformatted json string (caller must EEBUS_FREE the result)
 */
static inline char* JsonUnformat(const std::string_view& s) {
  if (s.empty()) {
    return nullptr;
  }

  char* const out = static_cast<char*>(EEBUS_MALLOC(s.size() + 1));
  if (!out) {
    return nullptr;
  }

  size_t j       = 0;
  bool in_string = false;
  for (size_t i = 0; i < s.size(); ++i) {
    const char c = s[i];
    if (in_string) {
      out[j++] = c;
      if ((c == '\\') && (i + 1 < s.size())) {
        out[j++] = s[++i];
      } else if (c == '"') {
        in_string = false;
      }
    } else if (c == '"') {
      in_string = true;
      out[j++]  = c;
    } else if ((c != ' ') && (c != '\t') && (c != '\n') && (c != '\r')) {
      out[j++] = c;
    }
  }

  out[j] = '\0';
  return out;
}

static inline void JsonFree(void* p) {
  EEBUS_FREE(p);
}

#endif  // TESTS_SRC_JSON_H_
