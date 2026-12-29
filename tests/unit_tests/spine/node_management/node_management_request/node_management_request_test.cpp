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
 * @brief Binding and subscription requests received by the NodeManagement feature of a SPINE device.
 *
 * The messages are fed to the device like those of a connected remote device, so the whole path is exercised: from the
 * datagram parser through the NodeManagement handlers to the binding and subscription managers. The remote device
 * can leave out any part of a request, the device must reject such a message without crashing.
 */

#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <tuple>

#include "mocks/ship/ship_connection/data_writer_mock.h"
#include "src/spine/model/error_types.h"
#include "tests/unit_tests/use_case/use_case_test_fixture.h"

using ::testing::_;
using ::testing::AnyNumber;

namespace {

// The names of the elements of the binding and of the subscription management calls
struct CallNames {
  const char* family;
  const char* request_cmd;
  const char* request_field;
  const char* delete_cmd;
  const char* delete_field;
};

constexpr CallNames kBindingCalls = {
    .family        = "Binding",
    .request_cmd   = "nodeManagementBindingRequestCall",
    .request_field = "bindingRequest",
    .delete_cmd    = "nodeManagementBindingDeleteCall",
    .delete_field  = "bindingDelete",
};

constexpr CallNames kSubscriptionCalls = {
    .family        = "Subscription",
    .request_cmd   = "nodeManagementSubscriptionRequestCall",
    .request_field = "subscriptionRequest",
    .delete_cmd    = "nodeManagementSubscriptionDeleteCall",
    .delete_field  = "subscriptionDelete",
};

enum class Call { kRequest, kDelete };

// Parts of a request, JSON texts to be joined with ",". The NodeManagement feature (entity 0, feature 0) exists in both
// devices, entity 9 does not. The address of the remote device is not known before it is discovered, so the client
// addresses have no device
#define LOCAL_DEVICE R"({"device": "d:_n:HeatPump_123456789"})"

#define CLIENT_NODE_MANAGEMENT R"({"clientAddress": [{"entity": [0]}, {"feature": 0}]})"
#define SERVER_NODE_MANAGEMENT R"({"serverAddress": [)" LOCAL_DEVICE R"(, {"entity": [0]}, {"feature": 0}]})"
#define CLIENT_NO_SUCH_FEATURE R"({"clientAddress": [{"entity": [9]}, {"feature": 9}]})"
#define SERVER_NO_SUCH_FEATURE R"({"serverAddress": [)" LOCAL_DEVICE R"(, {"entity": [9]}, {"feature": 9}]})"
#define CLIENT_WITHOUT_FEATURE R"({"clientAddress": [{"entity": [0]}]})"
#define SERVER_WITHOUT_FEATURE R"({"serverAddress": [)" LOCAL_DEVICE R"(, {"entity": [0]}]})"
#define SERVER_FEATURE_TYPE R"({"serverFeatureType": "NodeManagement"})"

// The datagram of a call that a remote device sends to the NodeManagement feature of the device: the first %s is the
// command, the second one its element
constexpr char kDatagramFormat[] = R"({
  "datagram": [
    {
      "header": [
        {"specificationVersion": "1.3.0"},
        {"addressSource": [{"device": "d:_n:Remote_123456789"}, {"entity": [0]}, {"feature": 0}]},
        {"addressDestination": [{"entity": [0]}, {"feature": 0}]},
        {"msgCounter": 1},
        {"cmdClassifier": "call"}
      ]
    },
    {
      "payload": [
        {"cmd": [[{"%s": [%s]}]]}
      ]
    }
  ]
})";

// The request or the delete element of a call: the field and its content
constexpr char kElementFormat[] = R"({"%s": [%s]})";

// A malformed content of the request or the delete element, and what the device answers to it in each call
struct MalformedCase {
  const char* name;
  // The content of the element. nullptr leaves the whole element out
  const char* content;
  EebusError request_result;
  EebusError delete_result;
};

using MalformedParam = std::tuple<const CallNames*, Call, MalformedCase>;

std::string MalformedParamName(const ::testing::TestParamInfo<MalformedParam>& info) {
  const auto& [calls, call, malformed] = info.param;
  return std::string(calls->family) + (call == Call::kRequest ? "Request" : "Delete") + malformed.name;
}

}  // namespace

class NodeManagementTestBase : public UseCaseTestFixture {
 public:
  NodeManagementTestBase() : UseCaseTestFixture("HeatGenerationSystem", "HeatPump", "123456789") {}

 protected:
  void SetUpUseCase() override {
    // The replies and the notifications of the device are not of interest
    EXPECT_CALL(*data_write_mock_->gmock, WriteMessage(_, _, _)).Times(AnyNumber());
  }

  void TearDownUseCase() override {}

  /**
   * @brief Feeds a binding or subscription call of the remote device to the device.
   * @param calls Names of the elements of the binding or the subscription calls
   * @param call Whether the call is the request or the delete one
   * @param content Content of the request or the delete element, nullptr to leave the element out
   * @return The result of processing the call
   */
  EebusError Receive(const CallNames& calls, Call call, const char* content) {
    const char* const cmd   = (call == Call::kRequest) ? calls.request_cmd : calls.delete_cmd;
    const char* const field = (call == Call::kRequest) ? calls.request_field : calls.delete_field;

    std::string element;
    if (content != nullptr) {
      element = Print(kElementFormat, field, content);
    }

    const std::string datagram = Print(kDatagramFormat, cmd, element.c_str());
    return HandleMessageResult(datagram.c_str());
  }

 private:
  /**
   * @brief Prints two strings with a printf() style format.
   * @param format The format, with two %s
   * @param first The string for the first %s
   * @param second The string for the second %s
   * @return The printed text
   */
  static std::string Print(const char* format, const char* first, const char* second) {
    const int size = snprintf(nullptr, 0, format, first, second);
    std::string text(static_cast<size_t>(size) + 1, '\0');
    snprintf(text.data(), text.size(), format, first, second);
    text.resize(static_cast<size_t>(size));
    return text;
  }
};

class NodeManagementRequestTest : public NodeManagementTestBase,
                                  public ::testing::WithParamInterface<MalformedParam> {};

TEST_P(NodeManagementRequestTest, RejectsTheMalformedCallWithoutCrashing) {
  const auto& [calls, call, malformed] = GetParam();

  const EebusError expected = (call == Call::kRequest) ? malformed.request_result : malformed.delete_result;

  EXPECT_EQ(Receive(*calls, call, malformed.content), expected);
}

// A request to an unknown client feature changes nothing. A delete call looks the client feature up first and fails
INSTANTIATE_TEST_SUITE_P(
    Calls,
    NodeManagementRequestTest,
    ::testing::Combine(
        ::testing::Values(&kBindingCalls, &kSubscriptionCalls),
        ::testing::Values(Call::kRequest, Call::kDelete),
        ::testing::Values(
            MalformedCase{
                .name           = "WithoutTheElement",
                .content        = nullptr,
                .request_result = kEebusErrorInputArgumentNull,
                .delete_result  = kEebusErrorInputArgumentNull
            },
            MalformedCase{
                .name           = "WithoutAddresses",
                .content        = "",
                .request_result = kEebusErrorInputArgument,
                .delete_result  = kEebusErrorInputArgument
            },
            MalformedCase{
                .name           = "WithoutClientAddress",
                .content        = SERVER_NODE_MANAGEMENT,
                .request_result = kEebusErrorInputArgument,
                .delete_result  = kEebusErrorInputArgument
            },
            MalformedCase{
                .name           = "WithoutServerAddress",
                .content        = CLIENT_NODE_MANAGEMENT,
                .request_result = kEebusErrorInputArgument,
                .delete_result  = kEebusErrorInputArgument
            },
            MalformedCase{
                .name           = "WithClientAddressWithoutFeature",
                .content        = CLIENT_WITHOUT_FEATURE "," SERVER_NODE_MANAGEMENT,
                .request_result = kEebusErrorInputArgument,
                .delete_result  = kEebusErrorInputArgument
            },
            MalformedCase{
                .name           = "WithServerAddressWithoutFeature",
                .content        = CLIENT_NODE_MANAGEMENT "," SERVER_WITHOUT_FEATURE,
                .request_result = kEebusErrorInputArgument,
                .delete_result  = kEebusErrorInputArgument
            },
            MalformedCase{
                .name           = "ToUnknownClientFeature",
                .content        = CLIENT_NO_SUCH_FEATURE "," SERVER_NODE_MANAGEMENT,
                .request_result = kEebusErrorNoChange,
                .delete_result  = kEebusErrorInputArgumentNull
            },
            MalformedCase{
                .name           = "ToUnknownServerFeature",
                .content        = CLIENT_NODE_MANAGEMENT "," SERVER_NO_SUCH_FEATURE,
                .request_result = kEebusErrorNoChange,
                .delete_result  = kEebusErrorNoChange
            },
            MalformedCase{
                .name           = "ToUnknownFeatures",
                .content        = CLIENT_NO_SUCH_FEATURE "," SERVER_NO_SUCH_FEATURE,
                .request_result = kEebusErrorNoChange,
                .delete_result  = kEebusErrorInputArgumentNull
            }
        )
    ),
    MalformedParamName
);

// The valid requests the malformed ones are compared to. The NodeManagement feature has the role "special", a binding
// to it cannot be deleted, so only the subscription is deleted.
class NodeManagementBindingTest : public NodeManagementTestBase {};
class NodeManagementSubscriptionTest : public NodeManagementTestBase {};

TEST_F(NodeManagementBindingTest, AcceptsTheRequestOnlyOnce) {
  constexpr char kRequest[] = CLIENT_NODE_MANAGEMENT "," SERVER_NODE_MANAGEMENT "," SERVER_FEATURE_TYPE;

  EXPECT_EQ(Receive(kBindingCalls, Call::kRequest, kRequest), kEebusErrorOk);
  EXPECT_EQ(Receive(kBindingCalls, Call::kRequest, kRequest), kEebusErrorNoChange);
}

TEST_F(NodeManagementSubscriptionTest, AcceptsTheRequestOnlyOnceAndRemovesIt) {
  constexpr char kAddresses[] = CLIENT_NODE_MANAGEMENT "," SERVER_NODE_MANAGEMENT;
  constexpr char kRequest[]   = CLIENT_NODE_MANAGEMENT "," SERVER_NODE_MANAGEMENT "," SERVER_FEATURE_TYPE;

  EXPECT_EQ(Receive(kSubscriptionCalls, Call::kDelete, kAddresses), kEebusErrorNoChange);
  EXPECT_EQ(Receive(kSubscriptionCalls, Call::kRequest, kRequest), kEebusErrorOk);
  EXPECT_EQ(Receive(kSubscriptionCalls, Call::kRequest, kRequest), kEebusErrorNoChange);
  EXPECT_EQ(Receive(kSubscriptionCalls, Call::kDelete, kAddresses), kEebusErrorOk);
  EXPECT_EQ(Receive(kSubscriptionCalls, Call::kDelete, kAddresses), kEebusErrorNoChange);
}
