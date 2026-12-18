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
 * @brief Datagrams received by a SPINE device from a connected remote device.
 *
 * The remote device can leave out any part of a datagram. The device must reject such a datagram with an error instead
 * of crashing. What makes a datagram valid is tested with the datagram model, these tests check that the device
 * applies it to the datagrams it receives.
 */

#include <gtest/gtest.h>

#include "mocks/ship/ship_connection/data_writer_mock.h"
#include "src/spine/model/error_types.h"
#include "tests/unit_tests/use_case/use_case_test_fixture.h"

using ::testing::_;
using ::testing::AnyNumber;

namespace {

// A read of the detailed discovery data without the address of its source
constexpr char kDatagramWithoutSourceAddress[] = R"({
  "datagram": [
    {
      "header": [
        {"specificationVersion": "1.3.0"},
        {"addressDestination": [{"entity": [0]}, {"feature": 0}]},
        {"msgCounter": 1},
        {"cmdClassifier": "read"}
      ]
    },
    {
      "payload": [
        {"cmd": [[{"nodeManagementDetailedDiscoveryData": []}]]}
      ]
    }
  ]
})";

// The same read with a complete header and no command
constexpr char kDatagramWithoutCommand[] = R"({
  "datagram": [
    {
      "header": [
        {"specificationVersion": "1.3.0"},
        {"addressSource": [{"device": "d:_n:Remote_123456789"}, {"entity": [0]}, {"feature": 0}]},
        {"addressDestination": [{"entity": [0]}, {"feature": 0}]},
        {"msgCounter": 1},
        {"cmdClassifier": "read"}
      ]
    },
    {
      "payload": []
    }
  ]
})";

}  // namespace

class DeviceLocalReceiveTest : public UseCaseTestFixture {
 protected:
  DeviceLocalReceiveTest() : UseCaseTestFixture("HeatGenerationSystem", "HeatPump", "123456789") {}

  void SetUpUseCase() override {
    // The replies of the device are not of interest
    EXPECT_CALL(*data_write_mock_->gmock, WriteMessage(_, _, _)).Times(AnyNumber());
  }

  void TearDownUseCase() override {}
};

TEST_F(DeviceLocalReceiveTest, RejectsDatagramWithoutSourceAddress) {
  EXPECT_EQ(HandleMessageResult(kDatagramWithoutSourceAddress), kEebusErrorInputArgument);
}

TEST_F(DeviceLocalReceiveTest, RejectsDatagramWithoutCommand) {
  EXPECT_EQ(HandleMessageResult(kDatagramWithoutCommand), kEebusErrorInputArgument);
}
