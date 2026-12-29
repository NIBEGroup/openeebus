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
#include "src/common/string_util.h"

#include <stddef.h>

#include <gtest/gtest.h>

#include <string>

struct StringNCompareParams {
  const char* a;
  const char* b;
  size_t n;
  bool expected;
};

class StringNCompareTest : public ::testing::TestWithParam<StringNCompareParams> {};

TEST_P(StringNCompareTest, ReturnsExpected) {
  const StringNCompareParams& p = GetParam();
  EXPECT_EQ(StringNCompare(p.a, p.b, p.n), p.expected);
}

INSTANTIATE_TEST_SUITE_P(
    StringNCompare,
    StringNCompareTest,
    ::testing::Values(
        // --- Match ---

        // Both strings equal and shorter than n
        StringNCompareParams{"abc", "abc", 5, true},
        // Both strings equal and exactly n characters long
        StringNCompareParams{"abcde", "abcde", 5, true},
        // Both empty, n = 0
        StringNCompareParams{"", "", 0, true},
        // Both empty, n > 0
        StringNCompareParams{"", "", 5, true},
        // Both longer than n and identical through position n are rejected (null-terminator check fails)
        StringNCompareParams{"abcde!X", "abcde!Y", 5, false},

        // --- No match ---

        // Different content, both shorter than n
        StringNCompareParams{"abc", "axc", 5, false},
        // Different content at last position, both exactly n characters long
        StringNCompareParams{"abcde", "abcdx", 5, false},
        // a is a prefix of b (b has extra trailing characters), n = length of a
        StringNCompareParams{"abcde", "abcdefgh", 5, false},
        // b is a prefix of a (a has extra trailing characters), n = length of b
        StringNCompareParams{"abcdefgh", "abcde", 5, false},
        // One is a prefix of the other, n larger than both lengths
        StringNCompareParams{"abc", "abcde", 10, false},
        // Both strings are longer than n; rejected because neither has a NUL terminator at index n
        StringNCompareParams{"abcde!", "abcde?", 5, false},
        // a empty, b non-empty, n = 0
        StringNCompareParams{"", "a", 0, false},
        // a non-empty, b empty, n = 0
        StringNCompareParams{"a", "", 0, false}
    )
);

struct StringBufferEqualsIgnoreCaseParams {
  const char* buf;
  size_t buf_len;
  const char* s;
  bool expected;
};

class StringBufferEqualsIgnoreCaseTest : public ::testing::TestWithParam<StringBufferEqualsIgnoreCaseParams> {};

TEST_P(StringBufferEqualsIgnoreCaseTest, ReturnsExpected) {
  const StringBufferEqualsIgnoreCaseParams& p = GetParam();
  EXPECT_EQ(StringBufferEqualsIgnoreCase(p.buf, p.buf_len, p.s), p.expected);
}

INSTANTIATE_TEST_SUITE_P(
    StringBufferEqualsIgnoreCase,
    StringBufferEqualsIgnoreCaseTest,
    ::testing::Values(
        // --- Match ---

        // Same characters
        StringBufferEqualsIgnoreCaseParams{"txtvers", 7, "txtvers", true},
        // Same characters in another case, either side
        StringBufferEqualsIgnoreCaseParams{"TxtVers", 7, "txtvers", true},
        StringBufferEqualsIgnoreCaseParams{"txtvers", 7, "TXTVERS", true},
        // Only buf_len characters of the buffer count; the buffer need not end there,
        // as with a key followed by "=value" in a TXT record
        StringBufferEqualsIgnoreCaseParams{"txtvers=1", 7, "txtvers", true},
        // Empty buffer and empty string
        StringBufferEqualsIgnoreCaseParams{"", 0, "", true},

        // --- No match ---

        // Different characters
        StringBufferEqualsIgnoreCaseParams{"txtvars", 7, "txtvers", false},
        // The buffer holds only a prefix of the string
        StringBufferEqualsIgnoreCaseParams{"txtver", 6, "txtvers", false},
        // The buffer holds more than the string
        StringBufferEqualsIgnoreCaseParams{"txtvers1", 8, "txtvers", false},
        // Empty buffer, non-empty string
        StringBufferEqualsIgnoreCaseParams{"", 0, "a", false},
        // NULL on either side
        StringBufferEqualsIgnoreCaseParams{nullptr, 0, "", false},
        StringBufferEqualsIgnoreCaseParams{"", 0, nullptr, false}
    )
);
TEST(StringCompareIgnoreCaseTest, OrdersLikeStrcasecmpAndIgnoresCase) {
  EXPECT_EQ(StringCompareIgnoreCase("abc", "ABC"), 0);
  EXPECT_EQ(StringCompareIgnoreCase("3b4b48a1", "3B4B48A1"), 0);
  EXPECT_LT(StringCompareIgnoreCase("3b4b", "40c6"), 0);
  EXPECT_GT(StringCompareIgnoreCase("40C6", "3b4b"), 0);
  EXPECT_LT(StringCompareIgnoreCase("ab", "abc"), 0);
  EXPECT_GT(StringCompareIgnoreCase("abc", "ab"), 0);
  EXPECT_LT(StringCompareIgnoreCase("", "a"), 0);
}

TEST(StringCompareIgnoreCaseTest, NullSortsFirst) {
  EXPECT_EQ(StringCompareIgnoreCase(nullptr, nullptr), 0);
  EXPECT_LT(StringCompareIgnoreCase(nullptr, "a"), 0);
  EXPECT_GT(StringCompareIgnoreCase("a", nullptr), 0);
}

TEST(StringNEqualsIgnoreCaseTest, IgnoresTheCaseOfAsciiLettersOnly) {
  EXPECT_TRUE(StringNEqualsIgnoreCase("AbC-1", "aBc-1", 5));
  EXPECT_TRUE(StringNEqualsIgnoreCase("a", "b", 0));
  EXPECT_FALSE(StringNEqualsIgnoreCase("abc", "abd", 3));

  // Only n bytes count
  EXPECT_TRUE(StringNEqualsIgnoreCase("abcX", "ABCY", 3));

  // '[' and '{', '@' and '`' are 0x20 apart like a letter and its capital, but they are no letters
  EXPECT_FALSE(StringNEqualsIgnoreCase("[", "{", 1));
  EXPECT_FALSE(StringNEqualsIgnoreCase("@", "`", 1));
}

TEST(StringNEqualsIgnoreCaseTest, ComparesOtherBytesAsTheyAre) {
  // C3 89 is a capital E with an acute accent in UTF-8, C3 A9 the small one: not folded in the "C" locale
  EXPECT_TRUE(StringNEqualsIgnoreCase("\xC3\xA9", "\xC3\xA9", 2));
  EXPECT_FALSE(StringNEqualsIgnoreCase("\xC3\x89", "\xC3\xA9", 2));

  // A NUL byte is a byte like any other
  const char a[] = {'a', '\0', 'B'};
  const char b[] = {'A', '\0', 'b'};
  const char c[] = {'A', '\0', 'c'};
  EXPECT_TRUE(StringNEqualsIgnoreCase(a, b, 3));
  EXPECT_FALSE(StringNEqualsIgnoreCase(a, c, 3));
}

TEST(StringNEqualsIgnoreCaseTest, NullIsNeverEqual) {
  EXPECT_FALSE(StringNEqualsIgnoreCase(nullptr, "a", 1));
  EXPECT_FALSE(StringNEqualsIgnoreCase("a", nullptr, 1));
  EXPECT_FALSE(StringNEqualsIgnoreCase(nullptr, nullptr, 0));
}

namespace {

// The list is modified by the function, so every call gets its own copy
bool ListHasToken(const char* list, const char* token) {
  std::string copy{list};
  return StringListHasTokenIgnoreCase(copy.data(), ", \t", token);
}

}  // namespace

TEST(StringListHasTokenIgnoreCaseTest, FindsAnItemOfTheList) {
  EXPECT_TRUE(ListHasToken("Upgrade", "Upgrade"));
  EXPECT_TRUE(ListHasToken("keep-alive, Upgrade", "Upgrade"));
  EXPECT_TRUE(ListHasToken("keep-alive,Upgrade", "keep-alive"));
  EXPECT_TRUE(ListHasToken("a \t b,\tc", "c"));
}

TEST(StringListHasTokenIgnoreCaseTest, IgnoresTheCase) {
  EXPECT_TRUE(ListHasToken("keep-alive, UPGRADE", "upgrade"));
  EXPECT_TRUE(ListHasToken("Ship", "sHIP"));
}

TEST(StringListHasTokenIgnoreCaseTest, ComparesWholeItems) {
  EXPECT_FALSE(ListHasToken("shipx", "ship"));
  EXPECT_FALSE(ListHasToken("xship", "ship"));
  EXPECT_FALSE(ListHasToken("ship-v2, chat", "ship"));
  EXPECT_FALSE(ListHasToken("chat", "ship"));
}

TEST(StringListHasTokenIgnoreCaseTest, EmptyListHasNoItem) {
  EXPECT_FALSE(ListHasToken("", "ship"));
  EXPECT_FALSE(ListHasToken(" ,\t, ", "ship"));
}

TEST(StringListHasTokenIgnoreCaseTest, UsesTheGivenDelimiters) {
  std::string list{"a;b c"};
  EXPECT_TRUE(StringListHasTokenIgnoreCase(list.data(), ";", "b c"));

  list = "a;b c";
  EXPECT_FALSE(StringListHasTokenIgnoreCase(list.data(), ";", "c"));
}

TEST(StringToUint16Test, ConvertsDecimalNumbersOfTheRange) {
  uint16_t n = 1;
  EXPECT_TRUE(StringToUint16("0", &n));
  EXPECT_EQ(n, 0);
  EXPECT_TRUE(StringToUint16("4712", &n));
  EXPECT_EQ(n, 4712);
  EXPECT_TRUE(StringToUint16("65535", &n));
  EXPECT_EQ(n, 65535);
  EXPECT_TRUE(StringToUint16("007", &n));
  EXPECT_EQ(n, 7);
}

TEST(StringToUint16Test, RejectsValuesOutOfTheRange) {
  uint16_t n = 42;
  EXPECT_FALSE(StringToUint16("65536", &n));
  EXPECT_FALSE(StringToUint16("4294967296", &n));
  EXPECT_FALSE(StringToUint16("99999999999999999999999", &n));
  EXPECT_EQ(n, 42);
}

TEST(StringToUint16Test, RejectsWhatIsNotOneDecimalNumber) {
  uint16_t n = 42;
  EXPECT_FALSE(StringToUint16(nullptr, &n));
  EXPECT_FALSE(StringToUint16("", &n));
  EXPECT_FALSE(StringToUint16("abc", &n));
  EXPECT_FALSE(StringToUint16("80abc", &n));
  EXPECT_FALSE(StringToUint16("80 ", &n));
  EXPECT_FALSE(StringToUint16(" 80", &n));
  EXPECT_FALSE(StringToUint16("+80", &n));
  EXPECT_FALSE(StringToUint16("-1", &n));
  EXPECT_FALSE(StringToUint16("0x50", &n));
  EXPECT_FALSE(StringToUint16("8.0", &n));
  EXPECT_EQ(n, 42);
}

TEST(StringToUint16Test, OutCanBeNullToOnlyValidate) {
  EXPECT_TRUE(StringToUint16("80", nullptr));
  EXPECT_FALSE(StringToUint16("80x", nullptr));
}
