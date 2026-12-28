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
 * @brief SPINE Sender Raw() unit tests
 */

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "src/spine/device/sender.h"
#include "src/spine/device/sender_internal.h"
#include "src/spine/model/actuator_level_types.h"
#include "src/spine/model/model.h"
#include "tests/unit_tests/spine/device/sender/sender_test_suite.h"
#include "tests/unit_tests/spine/model/feature_address_test_data.h"

using testing::_;
using testing::Invoke;
using testing::WithArgs;

class SenderRawTests : public SenderTestSuite {
 protected:
  /** Expects one message to the data writer, with exactly these bytes and the terminating zero */
  void ExpectRawMessageWrite(const std::string& msg_expected) {
    EXPECT_CALL(*GetWriterMock()->gmock, WriteMessage(_, _, _))
        .WillOnce(WithArgs<1, 2>(Invoke([msg_expected](const uint8_t* msg, size_t msg_size) {
          EXPECT_EQ(msg_size, msg_expected.size() + 1);
          EXPECT_STREQ(msg_expected.c_str(), reinterpret_cast<const char*>(msg));
        })));
  }
};

TEST_F(SenderRawTests, SendsAValidDatagramAsItIs) {
  const std::string datagram = R"({"datagram":[{"header":[{"msgCounter":900001}]},{"payload":[{"cmd":[[{}]]}]}]})";

  ExpectRawMessageWrite(datagram);

  EXPECT_EQ(SEND_RAW(GetSender(), datagram.c_str()), kEebusErrorOk);
}

TEST_F(SenderRawTests, SendsABrokenDatagramAsItIs) {
  // Truncated, and the key is not closed: nothing parses or fixes it
  const std::string datagram = R"({"datagram":[{"header":[{"msgCounter)";

  ExpectRawMessageWrite(datagram);

  EXPECT_EQ(SEND_RAW(GetSender(), datagram.c_str()), kEebusErrorOk);
}

TEST_F(SenderRawTests, SendsAnEmptyStringAsItIs) {
  ExpectRawMessageWrite("");

  EXPECT_EQ(SEND_RAW(GetSender(), ""), kEebusErrorOk);
}

TEST_F(SenderRawTests, DoesNotUseTheMessageCounterOfTheSender) {
  std::unique_ptr<FeatureAddressType, decltype(&FeatureAddressDelete)> sender_addr{
      TestDataToFeatureAddress(FEATURE_ADDRESS_TEST_DATA("d:_i:Demo_EVSE-234567890", {5}, 5).get()),
      FeatureAddressDelete
  };
  std::unique_ptr<FeatureAddressType, decltype(&FeatureAddressDelete)> dest_addr{
      TestDataToFeatureAddress(FEATURE_ADDRESS_TEST_DATA("d:_i:36013_3019197057", {10}, 15).get()),
      FeatureAddressDelete
  };

  std::unique_ptr<void, std::function<void(void*)>> spine_data{
      ModelFunctionDataCreateEmpty(kFunctionTypeActuatorLevelData),
      [](void* p) -> void { ModelFunctionDataDelete(kFunctionTypeActuatorLevelData, p); }
  };
  ASSERT_NE(spine_data, nullptr);

  CmdType cmd = {
      .data_choice         = spine_data.get(),
      .data_choice_type_id = kFunctionTypeActuatorLevelData,
  };

  SenderObject* const sender = GetSender();
  SenderSetMsgCounter(sender, 4);

  EXPECT_CALL(*GetWriterMock()->gmock, WriteMessage(_, _, _)).Times(2);

  EXPECT_EQ(SEND_RAW(sender, R"({"datagram":[]})"), kEebusErrorOk);

  // The raw message did not use up a counter: the next one of the sender is still 5
  uint64_t msg_cnt = 0;
  EXPECT_EQ(SEND_WRITE(sender, sender_addr.get(), dest_addr.get(), &cmd, &msg_cnt), kEebusErrorOk);
  EXPECT_EQ(msg_cnt, 5u);
}

TEST_F(SenderRawTests, ReturnsAnErrorWithoutADatagram) {
  EXPECT_CALL(*GetWriterMock()->gmock, WriteMessage(_, _, _)).Times(0);

  EXPECT_EQ(SEND_RAW(GetSender(), nullptr), kEebusErrorInputArgumentNull);
}

TEST(SenderRawNoWriterTest, ReturnsAnErrorWithoutADataWriter) {
  std::unique_ptr<SenderObject, decltype(&SenderDelete)> sender{SenderCreate(nullptr), SenderDelete};
  ASSERT_NE(sender, nullptr);

  EXPECT_EQ(SEND_RAW(sender.get(), "{}"), kEebusErrorInit);
}
