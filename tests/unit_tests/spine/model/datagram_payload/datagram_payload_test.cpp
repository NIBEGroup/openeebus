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
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <memory>
#include <string_view>

#include "src/common/json/json_parse.h"
#include "src/spine/model/datagram.h"
#include "src/spine/model/datagram_internal.h"
#include "tests/unit_tests/json.h"
#include "tests/unit_tests/spine/model/datagram_payload/sma_destination_list_data_read.inc"
#include "tests/unit_tests/spine/model/datagram_payload/sma_destination_list_data_reply.inc"
#include "tests/unit_tests/spine/model/datagram_payload/sma_discovery_data_read.inc"
#include "tests/unit_tests/spine/model/datagram_payload/sma_discovery_data_reply.inc"
#include "tests/unit_tests/spine/model/datagram_payload/sma_result_data_result.inc"
#include "tests/unit_tests/spine/model/datagram_payload/sma_subscription_req_call.inc"
#include "tests/unit_tests/spine/model/datagram_payload/sma_use_case_data_read.inc"
#include "tests/unit_tests/spine/model/datagram_payload/sma_use_case_data_reply.inc"

using namespace std::literals;

struct PayloadTestInput {
  std::string_view description = ""sv;
  std::string_view msg         = ""sv;
};

std::ostream& operator<<(std::ostream& os, PayloadTestInput test_input) {
  return os << test_input.description;
}

class PayloadTests : public ::testing::TestWithParam<PayloadTestInput> {};

TEST_P(PayloadTests, PayloadTests) {
  // Arrange: Initialize the message buffer with parameters from test input
  std::unique_ptr<char[], decltype(&JsonFree)> s{JsonUnformat(GetParam().msg), JsonFree};
  ASSERT_NE(s, nullptr) << "Wrong test input!";

  // Act: Run the datagram parsing
  std::unique_ptr<DatagramType, decltype(&DatagramDelete)> datagram{DatagramParse(s.get()), DatagramDelete};

  // Assert: Verify with expected datagram fields,
  // then try to copy and serialize the obtained data
  ASSERT_NE(datagram, nullptr);
  ASSERT_NE(datagram->payload, nullptr);
  EXPECT_TRUE(DatagramPayloadIsValid(datagram->payload));

  std::unique_ptr<DatagramType, decltype(&DatagramDelete)> datagram_copy{DatagramCopy(datagram.get()), DatagramDelete};
  datagram.reset();

  std::unique_ptr<char[], decltype(&JsonFree)> serialized{DatagramPrintUnformatted(datagram_copy.get()), JsonFree};
  EXPECT_STREQ(serialized.get(), s.get());
}

TEST(PayloadIsValidTests, NoPayload) {
  EXPECT_FALSE(DatagramPayloadIsValid(nullptr));
}

TEST(PayloadIsValidTests, NoCommandList) {
  const PayloadType payload = {.cmd = nullptr, .cmd_size = 1};

  EXPECT_FALSE(DatagramPayloadIsValid(&payload));
}

TEST(PayloadIsValidTests, EmptyCommandList) {
  const CmdType* const cmds[] = {nullptr};
  const PayloadType payload   = {.cmd = cmds, .cmd_size = 0};

  EXPECT_FALSE(DatagramPayloadIsValid(&payload));
}

TEST(PayloadIsValidTests, NullCommand) {
  const CmdType* const cmds[] = {nullptr};
  const PayloadType payload   = {.cmd = cmds, .cmd_size = 1};

  EXPECT_FALSE(DatagramPayloadIsValid(&payload));
}

// The header of a valid datagram, and its payload with the given commands
constexpr char kDatagramFormat[] = R"({"datagram": [
  {"header": [
    {"specificationVersion": "1.3.0"},
    {"addressSource": [{"entity": [0]}, {"feature": 0}]},
    {"addressDestination": [{"entity": [0]}, {"feature": 0}]},
    {"msgCounter": 1},
    {"cmdClassifier": "read"}
  ]},
  {"payload": %s}
]})";

class DatagramIsValidTests : public ::testing::Test {
 protected:
  static bool IsValid(const char* payload) {
    char msg[512];
    snprintf(msg, sizeof(msg), kDatagramFormat, payload);

    std::unique_ptr<DatagramType, decltype(&DatagramDelete)> datagram{DatagramParse(msg), DatagramDelete};
    return (datagram != nullptr) && DatagramIsValid(datagram.get());
  }
};

TEST_F(DatagramIsValidTests, NoDatagram) {
  EXPECT_FALSE(DatagramIsValid(nullptr));
}

TEST_F(DatagramIsValidTests, ValidHeaderAndPayload) {
  EXPECT_TRUE(IsValid(R"([{"cmd": [[{"nodeManagementDetailedDiscoveryData": []}]]}])"));
}

TEST_F(DatagramIsValidTests, EmptyPayload) {
  EXPECT_FALSE(IsValid("[]"));
}

TEST_F(DatagramIsValidTests, NoHeader) {
  const DatagramType datagram = {.header = nullptr, .payload = nullptr};

  EXPECT_FALSE(DatagramIsValid(&datagram));
}

INSTANTIATE_TEST_SUITE_P(
    PayloadTests,
    PayloadTests,
    ::testing::Values(
        PayloadTestInput{
            .description = "Test SMA 2.0 Node Management Detailed Discovery Data read"sv,
            .msg         = sma_discovery_data_read,
        },
        PayloadTestInput{
            .description = "Test SMA 2.0 Node Management Detailed Discovery Data reply"sv,
            .msg         = sma_discovery_data_reply,
        },
        PayloadTestInput{
            .description = "Test SMA 2.0 Node Management Subscription Request call"sv,
            .msg         = sma_subscription_request_call,
        },
        PayloadTestInput{
            .description = "Test SMA 2.0 Node Management Use Case Data read"sv,
            .msg         = sma_use_case_data_read,
        },
        PayloadTestInput{
            .description = "Test SMA 2.0 Node Management Use Case Data reply"sv,
            .msg         = sma_use_case_data_reply,
        },
        PayloadTestInput{
            .description = "Test SMA 2.0 Result Data result"sv,
            .msg         = sma_result_data_result,
        },
        PayloadTestInput{
            .description = "Test SMA 2.0 Destination List Data read"sv,
            .msg         = sma_destination_list_data_read,
        },
        PayloadTestInput{
            .description = "Test SMA 2.0 Destination List Data reply"sv,
            .msg         = sma_destination_list_data_reply,
        }
    )
);

// Direct tests for JsonParseValidateValue: full JSON validation (stricter
// than JsonParseSkipValue, which only checks balanced delimiters).

TEST(JsonParseValidateValueTests, ValidObjectSucceedsTest) {
  EXPECT_NE(JsonParseValidateValue(R"({"key":"value"})"), nullptr);
}

TEST(JsonParseValidateValueTests, ValidNestedObjectSucceedsTest) {
  EXPECT_NE(JsonParseValidateValue(R"({"outer":{"inner":42}})"), nullptr);
}

TEST(JsonParseValidateValueTests, ValidArraySucceedsTest) {
  EXPECT_NE(JsonParseValidateValue(R"([1,2,3])"), nullptr);
}

TEST(JsonParseValidateValueTests, ValidArrayOfObjectsSucceedsTest) {
  EXPECT_NE(JsonParseValidateValue(R"([{"a":1},{"b":2}])"), nullptr);
}

TEST(JsonParseValidateValueTests, MissingValueAfterColonFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({"key":})"), nullptr);
}

TEST(JsonParseValidateValueTests, MissingValueInNestedObjectFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({"outer":{"key":}})"), nullptr);
}

TEST(JsonParseValidateValueTests, MissingValueInArrayElementFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"([{"key":}])"), nullptr);
}

TEST(JsonParseValidateValueTests, MissingColonFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({"key" "value"})"), nullptr);
}

TEST(JsonParseValidateValueTests, UnclosedObjectFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({"key":1)"), nullptr);
}

TEST(JsonParseValidateValueTests, UnclosedArrayFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"([1,2,3)"), nullptr);
}

TEST(JsonParseValidateValueTests, InvalidStringEscapeInValueFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({"key":"\q"})"), nullptr);
}

TEST(JsonParseValidateValueTests, ValidIntegerSucceedsTest) {
  EXPECT_NE(JsonParseValidateValue("42"), nullptr);
}

TEST(JsonParseValidateValueTests, ValidNegativeIntegerSucceedsTest) {
  EXPECT_NE(JsonParseValidateValue("-7"), nullptr);
}

TEST(JsonParseValidateValueTests, ValidFractionSucceedsTest) {
  EXPECT_NE(JsonParseValidateValue("1.5"), nullptr);
}

TEST(JsonParseValidateValueTests, ValidExponentSucceedsTest) {
  EXPECT_NE(JsonParseValidateValue("1e10"), nullptr);
}

TEST(JsonParseValidateValueTests, DoubleMinus_FailsTest) {
  EXPECT_EQ(JsonParseValidateValue("--1"), nullptr);
}

TEST(JsonParseValidateValueTests, DoubleDot_FailsTest) {
  EXPECT_EQ(JsonParseValidateValue("1..2"), nullptr);
}

TEST(JsonParseValidateValueTests, TrailingDot_FailsTest) {
  EXPECT_EQ(JsonParseValidateValue("1."), nullptr);
}

TEST(JsonParseValidateValueTests, BareMinusFailsTest) {
  EXPECT_EQ(JsonParseValidateValue("-"), nullptr);
}

TEST(JsonParseValidateValueTests, ExponentWithoutDigits_FailsTest) {
  EXPECT_EQ(JsonParseValidateValue("1e"), nullptr);
}

TEST(JsonParseValidateValueTests, LeadingCommaInObjectFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({,"key":"value"})"), nullptr);
}

TEST(JsonParseValidateValueTests, TrailingCommaInObjectFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({"key":"value",})"), nullptr);
}

TEST(JsonParseValidateValueTests, RepeatedCommaInObjectFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({"a":1,,"b":2})"), nullptr);
}

TEST(JsonParseValidateValueTests, MissingCommaBetweenObjectMembersFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"({"a":1"b":2})"), nullptr);
}

TEST(JsonParseValidateValueTests, LeadingCommaInArrayFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"([,1,2])"), nullptr);
}

TEST(JsonParseValidateValueTests, TrailingCommaInArrayFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"([1,2,])"), nullptr);
}

TEST(JsonParseValidateValueTests, RepeatedCommaInArrayFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"([1,,2])"), nullptr);
}

TEST(JsonParseValidateValueTests, MissingCommaBetweenArrayElementsFailsTest) {
  EXPECT_EQ(JsonParseValidateValue(R"([1 2])"), nullptr);
}

TEST(JsonParseValidateValueTests, ExcessivelyDeepNestingFailsTest) {
  // 32 brackets push the inner element to depth 32 (== JSON_VALIDATE_MAX_DEPTH), which is rejected.
  std::string deep(32, '[');
  deep += "1";
  deep += std::string(32, ']');
  EXPECT_EQ(JsonParseValidateValue(deep.c_str()), nullptr);
}

TEST(JsonParseValidateValueTests, UnescapedControlCharInStringFailsTest) {
  // Raw newline (0x0A) inside a JSON string must be rejected.
  EXPECT_EQ(JsonParseValidateValue("{\"key\":\"val\nue\"}"), nullptr);
}

TEST(JsonParseValidateValueTests, NestingJustBelowLimitSucceedsTest) {
  // 31 brackets keep the inner element at depth 31 (< JSON_VALIDATE_MAX_DEPTH), which is accepted.
  std::string deep(31, '[');
  deep += "1";
  deep += std::string(31, ']');
  EXPECT_NE(JsonParseValidateValue(deep.c_str()), nullptr);
}

// Tests for JsonParseFindKey: truncated input must not be accepted as valid.

TEST(JsonParseFindKeyTests, TruncatedObjectMissingClosingBraceFailsTest) {
  // Missing closing '}' — loop exits on NUL, must not succeed
  const char* value = nullptr;
  EXPECT_NE(JsonParseFindKey(R"({"connectionHello":[{"phase":"ready"}])", "connectionHello", &value), kEebusErrorOk);
}

TEST(JsonParseFindKeyTests, TruncatedArrayMissingClosingBracketFailsTest) {
  // Missing closing ']' — loop exits on NUL, must not succeed
  const char* value = nullptr;
  EXPECT_NE(JsonParseFindKey(R"([{"phase":"ready"})", "phase", &value), kEebusErrorOk);
}

TEST(JsonParseFindKeyTests, WellFormedObjectSucceedsTest) {
  const char* value = nullptr;
  EXPECT_EQ(JsonParseFindKey(R"({"phase":"ready"})", "phase", &value), kEebusErrorOk);
  EXPECT_NE(value, nullptr);
}

TEST(JsonParseFindKeyTests, WellFormedSequenceArraySucceedsTest) {
  const char* value = nullptr;
  EXPECT_EQ(JsonParseFindKey(R"([{"phase":"ready"}])", "phase", &value), kEebusErrorOk);
  EXPECT_NE(value, nullptr);
}

TEST(JsonParseFindKeyTests, MissingCommaBetweenObjectMembersFailsTest) {
  const char* value = nullptr;
  EXPECT_NE(JsonParseFindKey(R"({"connectionHello":[] "other":1})", "connectionHello", &value), kEebusErrorOk);
}

TEST(JsonParseFindKeyTests, LeadingCommaInObjectFailsTest) {
  const char* value = nullptr;
  EXPECT_NE(JsonParseFindKey(R"({,"phase":"ready"})", "phase", &value), kEebusErrorOk);
}

TEST(JsonParseFindKeyTests, TrailingCommaInObjectFailsTest) {
  const char* value = nullptr;
  EXPECT_NE(JsonParseFindKey(R"({"phase":"ready",})", "phase", &value), kEebusErrorOk);
}

TEST(JsonParseFindKeyTests, MissingCommaBetweenArrayElementsFailsTest) {
  const char* value = nullptr;
  EXPECT_NE(JsonParseFindKey(R"([{"phase":"ready"} {"other":1}])", "phase", &value), kEebusErrorOk);
}

TEST(JsonParseFindKeyTests, LeadingCommaInArrayFailsTest) {
  const char* value = nullptr;
  EXPECT_NE(JsonParseFindKey(R"([,{"phase":"ready"}])", "phase", &value), kEebusErrorOk);
}

TEST(JsonParseFindKeyTests, TrailingCommaInArrayFailsTest) {
  const char* value = nullptr;
  EXPECT_NE(JsonParseFindKey(R"([{"phase":"ready"},])", "phase", &value), kEebusErrorOk);
}

TEST(JsonParseFindKeyTests, WellFormedObjectMultipleMembersSucceedsTest) {
  const char* value = nullptr;
  EXPECT_EQ(JsonParseFindKey(R"({"a":1,"phase":"ready","b":2})", "phase", &value), kEebusErrorOk);
  EXPECT_NE(value, nullptr);
}
