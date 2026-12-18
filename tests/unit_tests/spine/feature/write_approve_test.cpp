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

#include "src/spine/node_management/node_management_internal.h"
#include "tests/unit_tests/spine/feature/write_approve_test_suite.h"

using std::literals::string_view_literals::operator""sv;
using ::testing::_;
using ::testing::Field;
using ::testing::Pointee;
using ::testing::Return;

class NodeManagementTableReplyTests : public WriteApproveTestSuite,
                                      public ::testing::WithParamInterface<FunctionType> {};

TEST_P(NodeManagementTableReplyTests, DispatchesOnlyTheCorrelatedReplyOnce) {
  const auto* address = FEATURE_GET_ADDRESS(FEATURE_OBJECT(feature_local_object_.get()));
  EXPECT_CALL(*feature_remote_mock_->gmock, GetAddress(::testing::_)).WillRepeatedly(::testing::Return(address));
  EXPECT_CALL(*feature_remote_mock_->gmock, GetEntity(::testing::_))
      .WillRepeatedly(::testing::Return(ENTITY_REMOTE_OBJECT(entity_remote_mock_.get())));
  EXPECT_CALL(
      *feature_remote_mock_->gmock,
      UpdateData(::testing::_, GetParam(), ::testing::_, ::testing::_, ::testing::_, true)
  )
      .WillRepeatedly(::testing::Return(kEebusErrorOk));

  int replies = 0;
  ASSERT_EQ(
      PENDING_REPLY_CONTAINER_ADD(
          FEATURE_LOCAL(feature_local_object_.get())->pending_replies,
          42,
          address,
          GetParam(),
          "mock_remote_device_ski",
          [](const ReplyMessage* reply, const FeatureAddressType*, EebusError err, void* context) {
            EXPECT_EQ(err, kEebusErrorOk);
            ASSERT_NE(reply, nullptr);
            EXPECT_EQ(reply->msg_cnt_ref, 42u);
            ++*static_cast<int*>(context);
          },
          &replies
      ),
      kEebusErrorOk
  );

  Message message          = CreateTestMessage(GetParam(), 100);
  message.cmd_classifier   = kCommandClassifierTypeReply;
  MsgCounterType reference = 43;
  header_mock_.msg_cnt_ref = &reference;
  auto dispatch            = [&]() {
    auto* node = NODE_MANAGEMENT(feature_local_object_.get());
    return GetParam() == kFunctionTypeNodeManagementSubscriptionData ? HandleMsgSubscriptionData(node, &message)
                                                                                : HandleMsgBindingData(node, &message);
  };
  EXPECT_EQ(dispatch(), kEebusErrorOk);
  EXPECT_EQ(replies, 0);
  reference = 42;
  EXPECT_EQ(dispatch(), kEebusErrorOk);
  EXPECT_EQ(replies, 1);
  EXPECT_EQ(dispatch(), kEebusErrorOk);
  EXPECT_EQ(replies, 1);
}

INSTANTIATE_TEST_SUITE_P(
    NodeManagementTables,
    NodeManagementTableReplyTests,
    ::testing::Values(kFunctionTypeNodeManagementSubscriptionData, kFunctionTypeNodeManagementBindingData)
);

struct WriteApproveTestInput {
  std::string_view description = ""sv;
  bool send_err                = false;

  std::vector<WriteApprovalCallback> cbs = {};
};

std::ostream& operator<<(std::ostream& os, WriteApproveTestInput test_input) {
  return os << test_input.description;
}

class WriteApproveTests : public WriteApproveTestSuite, public ::testing::WithParamInterface<WriteApproveTestInput> {
 protected:
  void SetUp() override {
    WriteApproveTestSuite::SetUp();

    // A remote device can write only the functions that allow it
    FEATURE_LOCAL_SET_FUNCTION_OPERATIONS(feature_local_object_.get(), kFunctionTypeActuatorLevelData, true, true);
  }
};

TEST_P(WriteApproveTests, WriteApproveTests) {
  FeatureLocal* feature_local = FEATURE_LOCAL(feature_local_object_.get());

  // Arrange: Add write approval callback to feature local
  for (const auto& cb : GetParam().cbs) {
    EebusError ret = FEATURE_LOCAL_ADD_WRITE_APPROVAL_CALLBACK(feature_local_object_.get(), cb, feature_local);
    EXPECT_EQ(ret, kEebusErrorOk);
  }

  EXPECT_EQ(VectorGetSize(&feature_local->wr_approval_cbs), GetParam().cbs.size());

  // Expect message parameters retrieved during handling
  EXPECT_CALL(*feature_remote_mock_->gmock, GetAddress(::testing::_))
      .Times(1)
      .WillOnce(::testing::Return(new FeatureAddressType()));

  EXPECT_CALL(*device_local_mock_->gmock, GetRemoteDeviceWithAddress(::testing::_, ::testing::_))
      .Times(1)
      .WillOnce(::testing::Return(DEVICE_REMOTE_OBJECT(device_remote_mock_.get())));

  EXPECT_CALL(*device_remote_mock_->gmock, GetFeatureWithAddress(::testing::_, ::testing::_))
      .Times(1)
      .WillOnce(::testing::Return(FEATURE_REMOTE_OBJECT(feature_remote_mock_.get())));

  // Setup expectations for sender error response or entity retrieval (process write request)
  if (GetParam().send_err) {
    EXPECT_CALL(*feature_remote_mock_->gmock, GetEntity(::testing::_))
        .Times(1)
        .WillOnce(::testing::Return(ENTITY_REMOTE_OBJECT(entity_remote_mock_.get())));
    EXPECT_CALL(*sender_mock_->gmock, ResultError(::testing::_, ::testing::_, ::testing::_, ::testing::_))
        .Times(1)
        .WillOnce(::testing::Return(kEebusErrorOk));
  } else {
    EXPECT_CALL(*feature_remote_mock_->gmock, GetEntity(FEATURE_REMOTE_OBJECT(feature_remote_mock_.get())))
        .WillRepeatedly(::testing::Return(ENTITY_REMOTE_OBJECT(entity_remote_mock_.get())));
  }

  // Create message to be approved or denied
  Message msg = CreateTestMessage(kFunctionTypeActuatorLevelData, 12345);

  // Verify no pending write requests before handling message
  EXPECT_EQ(PENDING_WRITE_REQUEST_CONTAINER_GET_SIZE(feature_local->pending_write_requests), 0);

  // Act: Handle messages
  EebusError ret = FEATURE_LOCAL_HANDLE_MESSAGE(feature_local_object_.get(), &msg);
  EXPECT_EQ(ret, kEebusErrorOk);

  // Assert: Verify with expected return value and number of pending write requests
  EXPECT_EQ(PENDING_WRITE_REQUEST_CONTAINER_GET_SIZE(feature_local->pending_write_requests), 0);
}

INSTANTIATE_TEST_SUITE_P(
    WriteApproveTests,
    WriteApproveTests,
    ::testing::Values(
        WriteApproveTestInput{
            .description = "Try to approve single write request before timeout"sv,
            .send_err    = false,
            .cbs         = {TryApproveWriteRequestBeforeTimeoutCallback},
},
        WriteApproveTestInput{
            .description = "Try to approve single write request after timeout"sv,
            .send_err    = true,
            .cbs         = {TryApproveWriteRequestAfterTimeoutCallback},
        },
        WriteApproveTestInput{
            .description = "Deny single write request"sv,
            .send_err    = true,
            .cbs         = {DenyWriteRequestCallback},
        },
        WriteApproveTestInput{
            .description = "Message approved multiple times"sv,
            .send_err    = false,
            .cbs         = {TryApproveShouldPass, TryApproveShouldPass},
        },
        WriteApproveTestInput{
            .description = "Message deny fails after successful message approve"sv,
            .send_err    = true,
            .cbs         = {TryApproveShouldPass, DenyShouldPass},
        },
        WriteApproveTestInput{
            .description = "Message approve fails after message is denied"sv,
            .send_err    = true,
            .cbs         = {DenyShouldPass, TryApproveShouldFail},
        },
        WriteApproveTestInput{
            .description = "Second message deny attempt fails"sv,
            .send_err    = true,
            .cbs         = {DenyShouldPass, DenyShouldFail},
        },
        WriteApproveTestInput{
            .description = "Write requiring two approvals only finalizes after both vote"sv,
            .send_err    = false,
            .cbs         = {TryApproveShouldBePending, TryApproveShouldFinalize},
        }
    )
);

// A remote device can write only the functions that allow it: the write is rejected before any approval callback runs
class WriteNotPermittedTests : public WriteApproveTestSuite {
 protected:
  void SetUp() override {
    WriteApproveTestSuite::SetUp();

    EXPECT_CALL(*feature_remote_mock_->gmock, GetEntity(_))
        .WillRepeatedly(Return(ENTITY_REMOTE_OBJECT(entity_remote_mock_.get())));

    approval_requests_ = 0;
    EXPECT_EQ(
        FEATURE_LOCAL_ADD_WRITE_APPROVAL_CALLBACK(
            feature_local_object_.get(),
            [](const Message*, void*) { ++approval_requests_; },
            nullptr
        ),
        kEebusErrorOk
    );
  }

  void SetOperations(FunctionType type, bool read, bool write, bool write_partial) {
    FunctionObject* const function = FeatureGetFunction(FEATURE(feature_local_object_.get()), type);
    ASSERT_NE(function, nullptr);
    FUNCTION_SET_OPERATIONS(function, read, false, write, write_partial);
  }

  // Expects exactly one error result with the given error number to be sent to the remote device
  void ExpectWriteRejected(ErrorNumberType error_number) {
    EXPECT_CALL(*sender_mock_->gmock, ResultError(_, _, _, Pointee(Field(&ErrorType::error_number, error_number))))
        .WillOnce(Return(kEebusErrorOk));
  }

  EebusError Write(FunctionType type, const FilterType* filter_partial = nullptr) {
    Message msg = CreateTestMessage(type, 1);

    msg.filter_partial = filter_partial;
    return FEATURE_LOCAL_HANDLE_MESSAGE(feature_local_object_.get(), &msg);
  }

  static int approval_requests_;
};

int WriteNotPermittedTests::approval_requests_ = 0;

TEST_F(WriteNotPermittedTests, ReadOnlyFunctionRejectsWrite) {
  SetOperations(kFunctionTypeActuatorLevelData, true, false, false);
  ExpectWriteRejected(kErrorNumberTypeCommandNotSupported);

  EXPECT_EQ(Write(kFunctionTypeActuatorLevelData), kEebusErrorOk);
  EXPECT_EQ(approval_requests_, 0);
}

TEST_F(WriteNotPermittedTests, FunctionWithoutOperationsRejectsWrite) {
  ExpectWriteRejected(kErrorNumberTypeCommandNotSupported);

  EXPECT_EQ(Write(kFunctionTypeActuatorLevelDescriptionData), kEebusErrorOk);
  EXPECT_EQ(approval_requests_, 0);
}

TEST_F(WriteNotPermittedTests, FunctionOfAnotherFeatureTypeRejectsWrite) {
  ExpectWriteRejected(kErrorNumberTypeCommandNotSupported);

  EXPECT_EQ(Write(kFunctionTypeMeasurementListData), kEebusErrorOk);
  EXPECT_EQ(approval_requests_, 0);
}

TEST_F(WriteNotPermittedTests, PartialWriteWithoutPartialPermissionIsRejected) {
  SetOperations(kFunctionTypeActuatorLevelData, true, true, false);
  ExpectWriteRejected(kErrorNumberTypeRestrictedFunctionExchangeCombinationNotSupported);

  const FilterType filter = {};
  EXPECT_EQ(Write(kFunctionTypeActuatorLevelData, &filter), kEebusErrorOk);
  EXPECT_EQ(approval_requests_, 0);
}

TEST_F(WriteNotPermittedTests, FullWriteIsStillAskedForApproval) {
  SetOperations(kFunctionTypeActuatorLevelData, true, true, false);
  EXPECT_CALL(*feature_remote_mock_->gmock, GetAddress(_)).WillRepeatedly(Return(nullptr));

  EXPECT_EQ(Write(kFunctionTypeActuatorLevelData), kEebusErrorOk);
  EXPECT_EQ(approval_requests_, 1);
}
