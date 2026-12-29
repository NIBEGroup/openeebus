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
 * @brief Lightweight JSON printing utilities.
 *
 * These functions follow the two-pass contract used by the EebusData
 * print_json_item vtable methods: pass buf == NULL to measure the number of
 * bytes that would be written, pass a real buffer to write them. The return
 * value is always the "would-have-been-written" count, excluding any NUL
 * terminator. Writes only happen when buf != NULL and buf_size is sufficient.
 */

#ifndef SRC_COMMON_JSON_JSON_PRINT_H_
#define SRC_COMMON_JSON_JSON_PRINT_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Encode a C string as a JSON string literal (with escaping).
 *
 * Output format: @c "s" where special characters are escaped per RFC 8259:
 * @c \", @c \\, @c \n, @c \r, @c \t, @c \b, @c \f.
 *
 * @param s        Null-terminated source string.
 * @param buf      Destination buffer, or NULL to measure only.
 * @param buf_size Capacity of @p buf in bytes.
 * @return Number of bytes that would be written (excluding NUL terminator).
 *         Only writes when @p buf != NULL and @p buf_size >= return value.
 */
size_t JsonPrintString(const char* s, char* buf, size_t buf_size);

/**
 * @brief Wrap a pre-formatted string in JSON double-quotes without escaping.
 *
 * Use when the source string is already known to be safe — e.g. enum names
 * or date/time strings produced by internal formatters.
 * Output format: @c "s".
 *
 * @param s        Null-terminated source string.
 * @param buf      Destination buffer, or NULL to measure only.
 * @param buf_size Capacity of @p buf in bytes.
 * @return Number of bytes that would be written (excluding NUL terminator).
 *         Only writes when @p buf != NULL and @p buf_size >= return value.
 */
size_t JsonPrintQuotedLiteral(const char* s, char* buf, size_t buf_size);

/**
 * @brief Write a single character at a given position in a buffer.
 *
 * Follows the two-pass contract: writes @p c to @p buf[@p pos] when
 * @p buf != NULL and @p pos < @p buf_size, otherwise only counts.
 *
 * @param buf      Destination buffer, or NULL to measure only.
 * @param pos      Current write position (byte offset into @p buf).
 * @param buf_size Capacity of @p buf in bytes.
 * @param c        Character to write.
 * @return @p pos + 1.
 */
size_t JsonPrintChar(char* buf, size_t pos, size_t buf_size, char c);

#ifdef __cplusplus
}
#endif

#endif  // SRC_COMMON_JSON_JSON_PRINT_H_
