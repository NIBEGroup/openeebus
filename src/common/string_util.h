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
 * @brief String utility
 */
#ifndef SRC_COMMON_STRING_UTIL_H_
#define SRC_COMMON_STRING_UTIL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "src/common/eebus_malloc.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Dynamically allocates a buffer and copies the string into it
 * @param src String to be copied
 * @return A copy of src string. Use StringDelete() to deallocate it
 */
char* StringCopy(const char* src);

/**
 * @brief Dynamically allocates a buffer, fills it with '\0' and then copies
 * up to n symbols from the string into it
 * @param src String to be copied
 * @param n Maximal number of number of symbols to be copied
 * @return A copy of src string. Use StringDelete() to deallocate it
 */
char* StringNCopy(const char* src, size_t n);

/**
 * @brief Deallocate the string
 * @param s String to be deallocated
 */
static inline void StringDelete(char* s) {
  if (s == NULL) {
    return;
  }

  EEBUS_FREE(s);
}

/**
 * @brief Check if the string specified is empty (string is NULL or zero length)
 * @param s String to be checked
 */
static inline bool StringIsEmpty(const char* s) {
  return (s == NULL) || (strlen(s) == 0);
}

/**
 * @brief Check if two strings are identical and no longer than n characters
 * @param a First string
 * @param b Second string
 * @param n Maximum allowed length of both strings
 * @return true if both strings are identical and their lengths do not exceed n
 */
bool StringNCompare(const char* a, const char* b, size_t n);

/**
 * @brief Case-insensitive string equality check
 * @param a First string (may be NULL)
 * @param b Second string (may be NULL)
 * @return true if both strings are equal ignoring case
 */
static inline bool StringEqualsIgnoreCase(const char* a, const char* b) {
  if ((a == NULL) || (b == NULL)) {
    return false;
  }
#ifdef _WIN32
  return _stricmp(a, b) == 0;
#else
  return strcasecmp(a, b) == 0;
#endif  // _WIN32
}

/**
 * @brief Equality of two buffers of the same length, ignoring the case
 *
 * The case is folded with tolower(), so it assumes the "C" locale, in which only the letters A to Z are folded and
 * every other byte, such as the bytes of a UTF-8 character, is compared as it is. This is how DNS compares names
 * (RFC 1035 section 2.3.3, RFC 6762 section 16). The buffers need not be NUL terminated and may contain NUL bytes.
 *
 * @param a First buffer, @p n bytes (may be NULL)
 * @param b Second buffer, @p n bytes (may be NULL)
 * @param n Number of bytes of both buffers
 * @return true if all the bytes are equal ignoring the case, false if a buffer is NULL
 */
bool StringNEqualsIgnoreCase(const char* a, const char* b, size_t n);

/**
 * @brief Case-insensitive equality of a buffer that is not NUL terminated and a string
 *
 * The whole of @p s has to match: a buffer holding only a prefix of it, or
 * more than it, is not equal.
 *
 * @param buf Characters to compare, need not be NUL terminated (may be NULL)
 * @param buf_len Number of characters in buf
 * @param s NUL terminated string (may be NULL)
 * @return true if buf holds exactly s, ignoring case
 */
bool StringBufferEqualsIgnoreCase(const char* buf, size_t buf_len, const char* s);

/**
 * @brief Case-insensitive string ordering, like strcasecmp() (which is not
 * available on every platform)
 * @param a First string (NULL sorts before any string)
 * @param b Second string (NULL sorts before any string)
 * @return <0, 0 or >0 if a is smaller than, equal to or bigger than b, ignoring case
 */
static inline int StringCompareIgnoreCase(const char* a, const char* b) {
  if ((a == NULL) || (b == NULL)) {
    return (a == b) ? 0 : ((a == NULL) ? -1 : 1);
  }
#ifdef _WIN32
  return _stricmp(a, b);
#else
  return strcasecmp(a, b);
#endif  // _WIN32
}

/**
 * @brief Dynamically allocates buffer and performs formatted sprintf() into it
 *
 * Transformed from Go fmt.Sprintf()
 *
 * @param format Format string
 * @return Result string. Use StringDelete() to deallocated it
 */
const char* StringFmtSprintf(const char* format, ...);

/**
 * @brief Remove the token from string
 * @param s String to be processed
 * @param token Token to be removed from string
 */
const char* StringRemoveToken(char* s, const char* token);

/**
 * @brief Converts a byte array into a hexadecimal string representation.
 *
 * This function takes a pointer to a byte array and its length, and returns
 * a dynamically allocated string containing the hexadecimal representation
 * of the byte array. Each byte is represented by two hexadecimal characters.
 *
 * @param data Pointer to the input byte array.
 * @param data_len Length of the input byte array.
 * @return A dynamically allocated string containing the hexadecimal
 *         representation of the input byte array. The caller is responsible
 *         for deallocating the returned string with StringDelete().
 */
char* StringWithHex(const uint8_t* data, size_t data_len);

/**
 * @brief Converts a byte array into an uppercase hexadecimal string representation.
 *
 * Behaves exactly like StringWithHex() but emits the digits A-F in uppercase.
 * Some EEBUS specifications require uppercase hexadecimal values on the wire,
 * e.g. the certificate fingerprints and nonces of a SHIP Pairing Service TXT
 * record (SHIP Pairing Service TS 1.0.0, section 5.4).
 *
 * @param data Pointer to the input byte array.
 * @param data_len Length of the input byte array.
 * @return A dynamically allocated string containing the uppercase hexadecimal
 *         representation of the input byte array. The caller is responsible
 *         for deallocating the returned string with StringDelete().
 */
char* StringWithHexUpper(const uint8_t* data, size_t data_len);

/**
 * @brief Converts a hexadecimal string into the byte array it represents.
 *
 * The inverse of StringWithHex() and StringWithHexUpper(). Digits of either
 * case are accepted. The conversion is exact: the string must hold precisely
 * two digits per requested byte and nothing else, so a value of the wrong
 * length is rejected rather than silently truncated or zero padded.
 *
 * @param s NUL terminated hexadecimal string of 2 * @p data_len digits.
 * @param data Buffer receiving the converted bytes.
 * @param data_len Number of bytes to write to @p data.
 * @return true if @p s was converted, false if it was NULL, of the wrong
 *         length, or contained a character that is not a hexadecimal digit.
 *         The contents of @p data are unspecified when false is returned.
 */
bool StringHexToBytes(const char* s, uint8_t* data, size_t data_len);

/**
 * @brief Converts a string of decimal digits to a 16-bit unsigned number, e.g. a TCP port from a command line.
 *
 * The conversion is strict: the whole string must be one decimal number. A sign, white space, trailing characters
 * and a value above UINT16_MAX are rejected, so nothing is silently truncated or wrapped.
 *
 * @param s NUL terminated string, e.g. "4712"
 * @param[out] out Receives the number. It is left unchanged when false is returned. Can be NULL to only validate.
 * @return true if @p s is a decimal number in the range 0..65535, false if it is NULL, empty or not such a number
 */
bool StringToUint16(const char* s, uint16_t* out);

/**
 * @brief Tokenizes a string based on specified delimiters.
 *
 * This function splits the input string into tokens using the provided
 * delimiters. It maintains context between successive calls to allow
 * continued tokenization of the same string.
 *
 * @param s The input string to be tokenized. On the first call, this should
 *          point to the string to be tokenized. On subsequent calls, this
 *          should be NULL to continue tokenizing the previous string.
 * @param delimiters A string containing all delimiter characters.
 * @param p A pointer to a char* variable that maintains context between
 *          successive calls. On the first call, this should point to a
 *          variable initialized to NULL. On subsequent calls, it should
 *          point to the same variable used in the previous call.
 * @return A pointer to the next token found in the string, or NULL if no
 *         more tokens are available.
 *
 * @note The input string is modified in place by replacing delimiter
 *       characters with null terminators ('\0'). The caller is responsible
 *       for ensuring that the input string is mutable and remains valid
 *       until all tokens have been processed.
 */
char* StringToken(char* s, const char* delimiters, char** p);

/**
 * @brief Checks whether a list of tokens contains a token, ignoring the case
 *
 * Meant for the values of HTTP headers such as "Connection: keep-alive, Upgrade".
 *
 * @param list Tokens separated by any of the delimiters. It is split with StringToken(), so it is modified in place
 *        and has to be mutable.
 * @param delimiters A string containing all delimiter characters
 * @param token Token to look for
 * @return true if one of the tokens of @p list is equal to @p token ignoring the case
 */
bool StringListHasTokenIgnoreCase(char* list, const char* delimiters, const char* token);

/**
 * @brief Converts all characters to uppercase
 * @param s String to be converted to uppercase
 * @return A new dynamically allocated string with all characters converted to uppercase. The caller is responsible for
 * deallocating the returned string with StringDelete().
 */
char* StringToUpper(const char* s);

/**
 * @brief Inserts a space every n characters
 * @param s String to be grouped
 * @param n Number of characters per group
 * @return A new dynamically allocated grouped string. The caller is responsible for deallocating the returned string
 * with StringDelete().
 */
char* StringGroupByN(const char* s, size_t n);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_COMMON_STRING_UTIL_H_
