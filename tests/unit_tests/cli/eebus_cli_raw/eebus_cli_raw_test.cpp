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
 * @brief EEBUS CLI raw datagram command unit tests
 */

#include "src/cli/eebus_cli_raw.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>

#include "mocks/service/service/eebus_service_mock.h"
#include "mocks/spine/device/device_local_mock.h"
#include "mocks/spine/device/device_remote_mock.h"
#include "mocks/spine/device/sender_mock.h"

using testing::_;
using testing::InSequence;
using testing::Return;
using testing::StrEq;

class EebusCliRawTest : public testing::Test {
 protected:
  void SetUp() override {
    ::testing::GMOCK_FLAG(verbose) = "error";  // The mocks' Destruct() calls are not of interest

    EXPECT_CALL(*service_->gmock, GetLocalDevice(_)).WillRepeatedly(Return(DEVICE_LOCAL_OBJECT(local_device_.get())));
    EXPECT_CALL(*remote_device_->gmock, GetSender(_)).WillRepeatedly(Return(SENDER_OBJECT(sender_.get())));

    raw_cli_.reset(RawCliCreate(EEBUS_SERVICE_OBJECT(service_.get())));
    ASSERT_NE(raw_cli_, nullptr);
  }

  void Handle(std::initializer_list<const char*> tokens) {
    const std::vector<const char*> args(tokens);
    EEBUS_CLI_HANDLER_HANDLE_CMD(raw_cli_.get(), args.data(), args.size());
  }

  std::unique_ptr<EebusServiceMock, decltype(&EebusServiceMockDelete)> service_{
      EebusServiceMockCreate(),
      EebusServiceMockDelete
  };
  std::unique_ptr<DeviceLocalMock, decltype(&DeviceLocalMockDelete)> local_device_{
      DeviceLocalMockCreate(),
      DeviceLocalMockDelete
  };
  std::unique_ptr<DeviceRemoteMock, decltype(&DeviceRemoteMockDelete)> remote_device_{
      DeviceRemoteMockCreate(),
      DeviceRemoteMockDelete
  };
  std::unique_ptr<SenderMock, decltype(&SenderMockDelete)> sender_{SenderMockCreate(), SenderMockDelete};
  std::unique_ptr<EebusCliHandlerObject, decltype(&RawCliDelete)> raw_cli_{nullptr, RawCliDelete};
};

TEST_F(EebusCliRawTest, SendsTheDatagramToTheRemoteDeviceUnderTheLockOfTheLocalDevice) {
  const InSequence in_sequence;

  EXPECT_CALL(*local_device_->gmock, Lock(_));
  EXPECT_CALL(*local_device_->gmock, GetRemoteDeviceWithSki(_, StrEq("0123abcd")))
      .WillOnce(Return(DEVICE_REMOTE_OBJECT(remote_device_.get())));
  EXPECT_CALL(*sender_->gmock, Raw(_, StrEq(R"x({"datagram":[]})x"))).WillOnce(Return(kEebusErrorOk));
  EXPECT_CALL(*local_device_->gmock, Unlock(_));

  Handle({"raw", "0123abcd", R"x({"datagram":[]})x"});
}

TEST_F(EebusCliRawTest, SendsADatagramWithSpacesAndBrokenJsonAsItIs) {
  // The CLI does not split the datagram: it arrives as one string
  const char* const datagram = R"({"datagram": [ {"header": [ {"msgCounter )";

  EXPECT_CALL(*local_device_->gmock, Lock(_));
  EXPECT_CALL(*local_device_->gmock, GetRemoteDeviceWithSki(_, _))
      .WillOnce(Return(DEVICE_REMOTE_OBJECT(remote_device_.get())));
  EXPECT_CALL(*sender_->gmock, Raw(_, StrEq(datagram))).WillOnce(Return(kEebusErrorOk));
  EXPECT_CALL(*local_device_->gmock, Unlock(_));

  Handle({"raw", "0123abcd", datagram});
}

TEST_F(EebusCliRawTest, SendsNothingToADeviceThatIsNotConnectedAndReleasesTheLock) {
  const InSequence in_sequence;

  EXPECT_CALL(*local_device_->gmock, Lock(_));
  EXPECT_CALL(*local_device_->gmock, GetRemoteDeviceWithSki(_, StrEq("ffff"))).WillOnce(Return(nullptr));
  EXPECT_CALL(*local_device_->gmock, Unlock(_));
  EXPECT_CALL(*sender_->gmock, Raw(_, _)).Times(0);

  Handle({"raw", "ffff", "{}"});
}

TEST_F(EebusCliRawTest, ReleasesTheLockWhenTheSenderFails) {
  const InSequence in_sequence;

  EXPECT_CALL(*local_device_->gmock, Lock(_));
  EXPECT_CALL(*local_device_->gmock, GetRemoteDeviceWithSki(_, _))
      .WillOnce(Return(DEVICE_REMOTE_OBJECT(remote_device_.get())));
  EXPECT_CALL(*sender_->gmock, Raw(_, _)).WillOnce(Return(kEebusErrorInit));
  EXPECT_CALL(*local_device_->gmock, Unlock(_));

  Handle({"raw", "0123abcd", "{}"});
}

TEST_F(EebusCliRawTest, SendsNothingWhenTheLocalDeviceIsNotAvailable) {
  // The service has no local device before it is set up and after it is stopped
  EXPECT_CALL(*service_->gmock, GetLocalDevice(_)).WillRepeatedly(Return(nullptr));
  EXPECT_CALL(*local_device_->gmock, Lock(_)).Times(0);
  EXPECT_CALL(*sender_->gmock, Raw(_, _)).Times(0);

  Handle({"raw", "0123abcd", "{}"});
}

TEST_F(EebusCliRawTest, NeedsTheSkiAndTheDatagram) {
  EXPECT_CALL(*local_device_->gmock, Lock(_)).Times(0);
  EXPECT_CALL(*sender_->gmock, Raw(_, _)).Times(0);

  Handle({"raw"});
  Handle({"raw", "0123abcd"});
  Handle({"raw", "0123abcd", "{}", "extra"});
}

TEST(EebusCliRawCreateTest, FailsWithoutAService) {
  EXPECT_EQ(RawCliCreate(nullptr), nullptr);
}
