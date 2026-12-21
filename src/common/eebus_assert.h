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
 * @file eebus_assert.h
 * @brief Functions for asserting conditions
 */

#ifndef SRC_COMMON_EEBUS_ASSERT_H_
#define SRC_COMMON_EEBUS_ASSERT_H_

#include <assert.h>
#include <stdio.h>

#if defined(__cplusplus)
extern "C" {
#endif  // __cplusplus

/**
 * @brief Asserts that the condition is true
 * @param cond Condition to assert
 */
#define EEBUS_ASSERT(cond) assert(cond)

/**
 * @brief Asserts that the condition should never be reached
 */
#define EEBUS_ASSERT_ALWAYS() EEBUS_ASSERT(0)

#define EEBUS_STATIC_ASSERT_CAT_(a, b) a##b
#define EEBUS_STATIC_ASSERT_CAT(a, b) EEBUS_STATIC_ASSERT_CAT_(a, b)

/**
 * @brief Asserts at compile time that the constant condition is true
 * @details Uses the static assert of the language: static_assert in C++, _Static_assert in C11 and later. A compiler
 *          without it gets a typedef of an array with a negative size, which fails the same way, but without the
 *          message. Use it at file scope, a typedef in a function can raise -Wunused-local-typedefs.
 * @param cond Constant condition to assert
 * @param msg String literal with the reason, it is shown when the condition is false
 */
#if defined(__cplusplus)
#define EEBUS_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#elif defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
#define EEBUS_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#else
#define EEBUS_STATIC_ASSERT(cond, msg) \
  typedef char EEBUS_STATIC_ASSERT_CAT(eebus_static_assert_, __LINE__)[(cond) ? 1 : -1]
#endif

#if defined(__cplusplus)
}
#endif  // __cplusplus

#endif  // SRC_COMMON_EEBUS_ASSERT_H_
