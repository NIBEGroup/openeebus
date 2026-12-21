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
 * @brief Lightweight recursive-descent JSON parser utilities.
 *
 * These functions operate directly on a null-terminated JSON string without
 * building an intermediate JSON tree. They are used by the EebusData
 * parse_json / parse_json_item vtable methods introduced to replace the
 * JsonParse -> tree-walk -> JsonDelete path in EebusDataBaseParse.
 */

#ifndef SRC_COMMON_JSON_JSON_PARSE_H_
#define SRC_COMMON_JSON_JSON_PARSE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/common/eebus_errors.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Return true when @p c is a character that may legally follow a JSON
 *        primitive token (number, @c true, @c false, @c null).
 *
 * Valid followers are: end-of-string, ASCII whitespace, @c , @c ] @c }.
 */
static inline bool JsonIsDelimiter(char c) {
  return c == '\0' || c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',' || c == ']' || c == '}';
}

/**
 * @brief Skip ASCII whitespace characters.
 * @return Pointer to first non-whitespace character.
 */
const char* JsonParseSkipWhitespace(const char* s);

/**
 * @brief Advance past a complete JSON value (object, array, string, number,
 *        bool, or null). Handles arbitrary nesting.
 * @return Pointer to the first character after the value, or NULL on error.
 */
const char* JsonParseSkipValue(const char* s);

/**
 * @brief Parse a JSON string literal. @p s must point to the opening @c ".
 *
 * Handles the common JSON escape sequences (@c \\n, @c \\t, @c \\r, @c \\\",
 * @c \\\\, @c \\/, @c \\b, @c \\f). @c \\uXXXX escapes are passed through
 * verbatim — EEBUS keys and values do not use them in practice.
 *
 * @param[in]  s    Pointer to opening @c ".
 * @param[out] end  Set to the character immediately after the closing @c ".
 * @return Newly-allocated null-terminated string (caller frees with
 *         EEBUS_FREE), or NULL on error (not a string / alloc failure).
 */
char* JsonParseString(const char* s, const char** end);

/**
 * @brief Parse a JSON integer into an @c int64_t. @p s must point to the
 *        first digit or a leading minus sign.
 *
 * @param[in]  s    Start of the number token.
 * @param[out] end  Set to the character immediately after the number.
 * @param[out] out  Receives the parsed value.
 * @return @c kEebusErrorOk or @c kEebusErrorParse (not a number or overflow).
 */
EebusError JsonParseInteger(const char* s, const char** end, int64_t* out);

/**
 * @brief Parse a JSON boolean (@c true / @c false).
 *
 * @param[in]  s    Must point to @c 't' or @c 'f'.
 * @param[out] end  Set to the character immediately after the token.
 * @param[out] out  Receives the parsed value.
 * @return @c kEebusErrorOk or @c kEebusErrorParse.
 */
EebusError JsonParseBool(const char* s, const char** end, bool* out);

/**
 * @brief Compare a raw JSON object-key (the text inside the surrounding
 *        double-quotes, @p raw_len bytes) with a plain C string @p name.
 *
 * EEBUS key names are plain ASCII, so escape processing is not needed.
 */
bool JsonParseKeyEquals(const char* raw, size_t raw_len, const char* name);

/**
 * @brief Find @p key in a JSON container and return a pointer to its value.
 *
 * The container may be:
 *   - A JSON object:        @c {"key":val,"key2":val2}
 *   - A sequence array:     @c [{"key":val},{"key2":val2}]  (EEBUS sequence
 *     format where each element is a single-key object)
 *
 * @param[in]  s        Pointer to the opening @c { or @c [.
 * @param[in]  key      Null-terminated key to search for.
 * @param[out] value_start_out  Set to the start of the value (after @c :), or NULL
 *                      when @p key is absent (absence is not an error).
 * @return @c kEebusErrorOk on success (found or absent), @c kEebusErrorParse
 *         on malformed JSON.
 */
EebusError JsonParseFindKey(const char* s, const char* key, const char** value_start_out);

/**
 * @brief Recursively validate a complete JSON value.
 *
 * Stricter than JsonParseSkipValue: validates object key-value syntax,
 * array element syntax, and string escape sequences.
 *
 * @param[in] s  Pointer to the start of the value (whitespace is skipped).
 * @return Pointer to the first character after the value, or NULL on error.
 */
const char* JsonParseValidateValue(const char* s);

#ifdef __cplusplus
}
#endif

#endif  // SRC_COMMON_JSON_JSON_PARSE_H_
