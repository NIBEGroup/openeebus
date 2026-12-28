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

#include <initializer_list>
#include <memory>

#include "src/spine/model/node_management_types.h"
#include "src/spine/subscription/subscription_manager.h"
#include "tests/unit_tests/mocks/spine/entity/entity_remote_mock.h"
#include "tests/unit_tests/spine/entry_managers/entry_manager_fixture.h"

namespace {

struct SubscriptionDataDeleter {
  void operator()(NodeManagementSubscriptionDataType* data) const {
    NodeManagementSubscriptionDataDelete(data);
  }
};

using SubscriptionDataPtr = std::unique_ptr<NodeManagementSubscriptionDataType, SubscriptionDataDeleter>;

}  // namespace

class SubscriptionManagerEntriesTest : public EntryManagerFixture {
 protected:
  void SetUp() override {
    EntryManagerFixture::SetUp();
    manager_.reset(SubscriptionManagerCreate(LocalDevice()));
    ASSERT_NE(manager_, nullptr);
  }

  void TearDown() override {
    manager_.reset();
    EntryManagerFixture::TearDown();
    EXPECT_EQ(AllocatorLiveCount(), 0u);
  }

  /** Adds the entries of the given feature pairs, in the given order */
  void AddEntries(std::initializer_list<Pair> pairs) {
    for (const Pair pair : pairs) {
      const SubscriptionManagementRequestCallType request = {
          .client_address      = ClientAddr(pair),
          .server_address      = ServerAddr(pair),
          .server_feature_type = nullptr,
      };

      ASSERT_EQ(
          SUBSCRIPTION_MANAGER_ADD_SUBSCRIPTION(manager_.get(), RemoteDevice(OwnerOf(pair)), &request),
          kEebusErrorOk
      );
    }
  }

  SubscriptionDataPtr CreateData(Device device) {
    return SubscriptionDataPtr{SUBSCRIPTION_MANAGER_CREATE_SUBSCRIPTION_DATA(manager_.get(), RemoteDevice(device))};
  }

  /** Checks that the entries of `data` are those of the given feature pairs, in that order */
  void ExpectEntries(const NodeManagementSubscriptionDataType& data, std::initializer_list<Pair> pairs) {
    ASSERT_EQ(data.subscription_entry_size, pairs.size());
    size_t k = 0;
    for (const Pair pair : pairs) {
      const SubscriptionManagementEntryDataType* const entry = data.subscription_entry[k];
      ASSERT_NE(entry, nullptr) << "entry " << k;
      EXPECT_TRUE(FeatureAddressCompare(entry->server_address, ServerAddr(pair))) << "entry " << k;
      EXPECT_TRUE(FeatureAddressCompare(entry->client_address, ClientAddr(pair))) << "entry " << k;
      ++k;
    }
  }

  std::unique_ptr<SubscriptionManagerObject, decltype(&SubscriptionManagerDelete)> manager_{
      nullptr,
      SubscriptionManagerDelete
  };
};

TEST_F(SubscriptionManagerEntriesTest, ReturnsAllEntriesOfADeviceWhenOtherDevicesEntriesAreInterleaved) {
  AddEntries({kPairA1, kPairB, kPairA2});

  const SubscriptionDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(SubscriptionManagerEntriesTest, ReturnsOnlyTheEntryOfTheOtherDeviceBetweenThoseOfTheFirst) {
  AddEntries({kPairA1, kPairB, kPairA2});

  const SubscriptionDataPtr data = CreateData(kDeviceB);

  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairB});
}

TEST_F(SubscriptionManagerEntriesTest, ReturnsEntriesOfADeviceWhoseEntriesComeLast) {
  AddEntries({kPairB, kPairA1, kPairA2});

  const SubscriptionDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(SubscriptionManagerEntriesTest, ReturnsEveryEntryOfADeviceThatOwnsThemAll) {
  AddEntries({kPairA1, kPairA2});

  const SubscriptionDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(SubscriptionManagerEntriesTest, ReturnsNoEntriesWhenTheDeviceHasNone) {
  AddEntries({kPairB});

  const SubscriptionDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  EXPECT_EQ(data->subscription_entry_size, 0u);
  EXPECT_EQ(data->subscription_entry, nullptr);
}

TEST_F(SubscriptionManagerEntriesTest, ReturnsNoEntriesWhenThereAreNoSubscriptions) {
  const SubscriptionDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  EXPECT_EQ(data->subscription_entry_size, 0u);
  EXPECT_EQ(data->subscription_entry, nullptr);
}

TEST_F(SubscriptionManagerEntriesTest, FailsCleanlyWhenAnAllocationFailsAnywhereWhileBuildingTheData) {
  // The entries of A are not at the start of the container
  AddEntries({kPairA1, kPairB, kPairA2});
  const size_t baseline = AllocatorLiveCount();

  // Let one more allocation succeed on every attempt, until the whole data is built
  bool built   = false;
  int failures = 0;
  for (int allowed = 0; !built; ++allowed) {
    ASSERT_LT(allowed, 1000) << "the data was never built";

    AllocatorFailAfter(allowed);
    SubscriptionDataPtr data = CreateData(kDeviceA);
    AllocatorFailAfter(-1);

    if (data == nullptr) {
      ++failures;
    } else {
      ExpectEntries(*data, {kPairA1, kPairA2});
      built = true;
    }

    data.reset();
    EXPECT_EQ(AllocatorLiveCount(), baseline) << "leak after " << allowed << " allowed allocations";
  }

  EXPECT_GT(failures, 0);
}

TEST_F(SubscriptionManagerEntriesTest, DoesNotLetADeviceDeleteTheSubscriptionOfAnotherDevice) {
  AddEntries({kPairA1, kPairB, kPairA2});

  // B names the client address of A, which the request is free to do: the sender is what counts
  const SubscriptionManagementDeleteCallType request = {
      .client_address = ClientAddr(kPairA1),
      .server_address = ServerAddr(kPairA1),
  };

  EXPECT_EQ(
      SUBSCRIPTION_MANAGER_REMOVE_SUBSCRIPTION(manager_.get(), RemoteDevice(kDeviceB), &request),
      kEebusErrorNoChange
  );

  const SubscriptionDataPtr data = CreateData(kDeviceA);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(SubscriptionManagerEntriesTest, DisconnectOfDeviceWithSpoofedAddressKeepsOtherDevicesSubscriptions) {
  AddEntries({kPairA1, kPairA2});

  const FeatureAddressType* const client_addr = ClientAddr(kPairA1);

  const EntityAddressType spoofed_addr = {
      .device      = client_addr->device,
      .entity      = client_addr->entity,
      .entity_size = client_addr->entity_size,
  };

  std::unique_ptr<EntityRemoteMock, decltype(&EntityRemoteMockDelete)> entity_mock(
      EntityRemoteMockCreate(),
      EntityRemoteMockDelete
  );

  ASSERT_NE(entity_mock, nullptr);
  EXPECT_CALL(*entity_mock->gmock, GetAddress(testing::_)).WillRepeatedly(testing::Return(&spoofed_addr));
  EXPECT_CALL(*entity_mock->gmock, GetDevice(testing::_)).WillRepeatedly(testing::Return(RemoteDevice(kDeviceB)));

  SUBSCRIPTION_MANAGER_REMOVE_ENTITY_SUBSCRIPTIONS(manager_.get(), ENTITY_REMOTE_OBJECT(entity_mock.get()));

  const SubscriptionDataPtr data = CreateData(kDeviceA);
  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(SubscriptionManagerEntriesTest, LetsADeviceDeleteItsOwnSubscription) {
  AddEntries({kPairA1, kPairB, kPairA2});

  const SubscriptionManagementDeleteCallType request = {
      .client_address = ClientAddr(kPairA1),
      .server_address = ServerAddr(kPairA1),
  };

  EXPECT_EQ(SUBSCRIPTION_MANAGER_REMOVE_SUBSCRIPTION(manager_.get(), RemoteDevice(kDeviceA), &request), kEebusErrorOk);

  const SubscriptionDataPtr data_a = CreateData(kDeviceA);
  ExpectEntries(*data_a, {kPairA2});

  const SubscriptionDataPtr data_b = CreateData(kDeviceB);
  ExpectEntries(*data_b, {kPairB});
}

TEST_F(SubscriptionManagerEntriesTest, RejectsASubscriptionToAFeatureWithTheWrongRoleWhateverTheType) {
  const SubscriptionManagementRequestCallType request = {
      .client_address      = ClientAddr(kPairA1),
      .server_address      = ServerAddr(kPairA1),
      .server_feature_type = nullptr,
  };

  SetServerRole(kPairA1, kRoleTypeClient);
  EXPECT_EQ(
      SUBSCRIPTION_MANAGER_ADD_SUBSCRIPTION(manager_.get(), RemoteDevice(kDeviceA), &request),
      kEebusErrorNoChange
  );

  SetServerRole(kPairA1, kRoleTypeServer);
  SetClientRole(kPairA1, kRoleTypeServer);
  EXPECT_EQ(
      SUBSCRIPTION_MANAGER_ADD_SUBSCRIPTION(manager_.get(), RemoteDevice(kDeviceA), &request),
      kEebusErrorNoChange
  );

  const SubscriptionDataPtr data = CreateData(kDeviceA);
  ExpectEntries(*data, {});
}

TEST_F(SubscriptionManagerEntriesTest, AcceptsASubscriptionBetweenFeaturesWithTheSpecialRole) {
  const SubscriptionManagementRequestCallType request = {
      .client_address      = ClientAddr(kPairA1),
      .server_address      = ServerAddr(kPairA1),
      .server_feature_type = nullptr,
  };

  SetServerRole(kPairA1, kRoleTypeSpecial);
  SetClientRole(kPairA1, kRoleTypeSpecial);
  EXPECT_EQ(SUBSCRIPTION_MANAGER_ADD_SUBSCRIPTION(manager_.get(), RemoteDevice(kDeviceA), &request), kEebusErrorOk);
}
