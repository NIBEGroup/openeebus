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
 * @brief EEBUS CLI remote command unit tests
 */

#include "src/cli/eebus_cli_remote.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "mocks/service/service/eebus_service_mock.h"

using testing::_;
using testing::StrEq;

class EebusCliRemoteTest : public testing::Test {
 protected:
  void SetUp() override {
    ::testing::GMOCK_FLAG(verbose) = "error";  // The mocks' Destruct() calls are not of interest

    remote_cli_.reset(RemoteCliCreate(EEBUS_SERVICE_OBJECT(service_.get())));
    ASSERT_NE(remote_cli_, nullptr);
  }

  void Handle(std::initializer_list<const char*> tokens) {
    const std::vector<const char*> args(tokens);
    EEBUS_CLI_HANDLER_HANDLE_CMD(remote_cli_.get(), args.data(), args.size());
  }

  std::unique_ptr<EebusServiceMock, decltype(&EebusServiceMockDelete)> service_{
      EebusServiceMockCreate(),
      EebusServiceMockDelete
  };
  std::unique_ptr<EebusCliHandlerObject, decltype(&RemoteCliDelete)> remote_cli_{nullptr, RemoteCliDelete};
};

TEST_F(EebusCliRemoteTest, AddsTheRemoteDeviceAsTrusted) {
  EXPECT_CALL(*service_->gmock, RegisterRemoteSki(_, StrEq("0123abcd"), true));
  EXPECT_CALL(*service_->gmock, UnregisterRemoteSki(_, _)).Times(0);

  Handle({"remote", "add", "0123abcd"});
}

TEST_F(EebusCliRemoteTest, RemovesTheRemoteDevice) {
  EXPECT_CALL(*service_->gmock, UnregisterRemoteSki(_, StrEq("0123abcd")));
  EXPECT_CALL(*service_->gmock, RegisterRemoteSki(_, _, _)).Times(0);

  Handle({"remote", "remove", "0123abcd"});
}

TEST_F(EebusCliRemoteTest, ChangesNothingForAMalformedCommand) {
  EXPECT_CALL(*service_->gmock, RegisterRemoteSki(_, _, _)).Times(0);
  EXPECT_CALL(*service_->gmock, UnregisterRemoteSki(_, _)).Times(0);

  Handle({"remote"});
  Handle({"remote", "add"});
  Handle({"remote", "add", ""});
  Handle({"remote", "add", "0123abcd", "extra"});
  Handle({"remote", "trust", "0123abcd"});
}

TEST(EebusCliRemoteCreateTest, FailsWithoutAService) {
  EXPECT_EQ(RemoteCliCreate(nullptr), nullptr);
}
