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

#include "src/spine/binding/binding_manager.h"
#include "src/spine/model/node_management_types.h"
#include "tests/unit_tests/mocks/spine/entity/entity_remote_mock.h"
#include "tests/unit_tests/spine/entry_managers/entry_manager_fixture.h"

namespace {

struct BindingDataDeleter {
  void operator()(NodeManagementBindingDataType* data) const {
    NodeManagementBindingDataDelete(data);
  }
};

using BindingDataPtr = std::unique_ptr<NodeManagementBindingDataType, BindingDataDeleter>;

}  // namespace

class BindingManagerEntriesTest : public EntryManagerFixture {
 protected:
  void SetUp() override {
    EntryManagerFixture::SetUp();
    manager_.reset(BindingManagerCreate(LocalDevice()));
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
      const BindingManagementRequestCallType request = {
          .client_address      = ClientAddr(pair),
          .server_address      = ServerAddr(pair),
          .server_feature_type = nullptr,
      };

      ASSERT_EQ(BINDING_MANAGER_ADD_BINDING(manager_.get(), RemoteDevice(OwnerOf(pair)), &request), kEebusErrorOk);
    }
  }

  BindingDataPtr CreateData(Device device) {
    return BindingDataPtr{BINDING_MANAGER_CREATE_BINDING_DATA(manager_.get(), RemoteDevice(device))};
  }

  /** Checks that the entries of `data` are those of the given feature pairs, in that order */
  void ExpectEntries(const NodeManagementBindingDataType& data, std::initializer_list<Pair> pairs) {
    ASSERT_EQ(data.binding_entry_size, pairs.size());
    size_t k = 0;
    for (const Pair pair : pairs) {
      const BindingManagementEntryDataType* const entry = data.binding_entry[k];
      ASSERT_NE(entry, nullptr) << "entry " << k;
      EXPECT_TRUE(FeatureAddressCompare(entry->server_address, ServerAddr(pair))) << "entry " << k;
      EXPECT_TRUE(FeatureAddressCompare(entry->client_address, ClientAddr(pair))) << "entry " << k;
      ++k;
    }
  }

  std::unique_ptr<BindingManagerObject, decltype(&BindingManagerDelete)> manager_{nullptr, BindingManagerDelete};
};

TEST_F(BindingManagerEntriesTest, ReturnsAllEntriesOfADeviceWhenOtherDevicesEntriesAreInterleaved) {
  AddEntries({kPairA1, kPairB, kPairA2});

  const BindingDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(BindingManagerEntriesTest, ReturnsOnlyTheEntryOfTheOtherDeviceBetweenThoseOfTheFirst) {
  AddEntries({kPairA1, kPairB, kPairA2});

  const BindingDataPtr data = CreateData(kDeviceB);

  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairB});
}

TEST_F(BindingManagerEntriesTest, ReturnsEntriesOfADeviceWhoseEntriesComeLast) {
  AddEntries({kPairB, kPairA1, kPairA2});

  const BindingDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(BindingManagerEntriesTest, ReturnsEveryEntryOfADeviceThatOwnsThemAll) {
  AddEntries({kPairA1, kPairA2});

  const BindingDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(BindingManagerEntriesTest, ReturnsNoEntriesWhenTheDeviceHasNone) {
  AddEntries({kPairB});

  const BindingDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  EXPECT_EQ(data->binding_entry_size, 0u);
  EXPECT_EQ(data->binding_entry, nullptr);
}

TEST_F(BindingManagerEntriesTest, ReturnsNoEntriesWhenThereAreNoBindings) {
  const BindingDataPtr data = CreateData(kDeviceA);

  ASSERT_NE(data, nullptr);
  EXPECT_EQ(data->binding_entry_size, 0u);
  EXPECT_EQ(data->binding_entry, nullptr);
}

TEST_F(BindingManagerEntriesTest, FailsCleanlyWhenAnAllocationFailsAnywhereWhileBuildingTheData) {
  // The entries of A are not at the start of the container
  AddEntries({kPairA1, kPairB, kPairA2});
  const size_t baseline = AllocatorLiveCount();

  // Let one more allocation succeed on every attempt, until the whole data is built
  bool built   = false;
  int failures = 0;
  for (int allowed = 0; !built; ++allowed) {
    ASSERT_LT(allowed, 1000) << "the data was never built";

    AllocatorFailAfter(allowed);
    BindingDataPtr data = CreateData(kDeviceA);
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

TEST_F(BindingManagerEntriesTest, DoesNotLetADeviceDeleteTheBindingOfAnotherDevice) {
  AddEntries({kPairA1, kPairB, kPairA2});

  // B names the client address of A, which the request is free to do: the sender is what counts
  const BindingManagementDeleteCallType request = {
      .client_address = ClientAddr(kPairA1),
      .server_address = ServerAddr(kPairA1),
  };

  EXPECT_EQ(BINDING_MANAGER_REMOVE_BINDING(manager_.get(), &request, RemoteDevice(kDeviceB)), kEebusErrorNoChange);

  const BindingDataPtr data = CreateData(kDeviceA);
  ExpectEntries(*data, {kPairA1, kPairA2});

  // The binding of A is still there, so nobody else can take the server feature over
  const BindingManagementRequestCallType takeover = {
      .client_address      = ClientAddr(kPairB),
      .server_address      = ServerAddr(kPairA1),
      .server_feature_type = nullptr,
  };

  EXPECT_EQ(BINDING_MANAGER_ADD_BINDING(manager_.get(), RemoteDevice(kDeviceB), &takeover), kEebusErrorNoChange);
}

TEST_F(BindingManagerEntriesTest, DisconnectOfDeviceWithSpoofedAddressKeepsOtherDevicesBindings) {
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

  BINDING_MANAGER_REMOVE_ENTITY_BINDINGS(manager_.get(), ENTITY_REMOTE_OBJECT(entity_mock.get()));

  const BindingDataPtr data = CreateData(kDeviceA);
  ASSERT_NE(data, nullptr);
  ExpectEntries(*data, {kPairA1, kPairA2});
}

TEST_F(BindingManagerEntriesTest, LetsADeviceDeleteItsOwnBinding) {
  AddEntries({kPairA1, kPairB, kPairA2});

  const BindingManagementDeleteCallType request = {
      .client_address = ClientAddr(kPairA1),
      .server_address = ServerAddr(kPairA1),
  };

  EXPECT_EQ(BINDING_MANAGER_REMOVE_BINDING(manager_.get(), &request, RemoteDevice(kDeviceA)), kEebusErrorOk);

  const BindingDataPtr data_a = CreateData(kDeviceA);
  ExpectEntries(*data_a, {kPairA2});

  const BindingDataPtr data_b = CreateData(kDeviceB);
  ExpectEntries(*data_b, {kPairB});
}

TEST_F(BindingManagerEntriesTest, RejectsABindingToAFeatureWithTheWrongRoleWhateverTheType) {
  const BindingManagementRequestCallType request = {
      .client_address      = ClientAddr(kPairA1),
      .server_address      = ServerAddr(kPairA1),
      .server_feature_type = nullptr,
  };

  SetServerRole(kPairA1, kRoleTypeClient);
  EXPECT_EQ(BINDING_MANAGER_ADD_BINDING(manager_.get(), RemoteDevice(kDeviceA), &request), kEebusErrorNoChange);

  SetServerRole(kPairA1, kRoleTypeServer);
  SetClientRole(kPairA1, kRoleTypeServer);
  EXPECT_EQ(BINDING_MANAGER_ADD_BINDING(manager_.get(), RemoteDevice(kDeviceA), &request), kEebusErrorNoChange);

  const BindingDataPtr data = CreateData(kDeviceA);
  ExpectEntries(*data, {});
}

TEST_F(BindingManagerEntriesTest, AcceptsABindingBetweenFeaturesWithTheSpecialRole) {
  const BindingManagementRequestCallType request = {
      .client_address      = ClientAddr(kPairA1),
      .server_address      = ServerAddr(kPairA1),
      .server_feature_type = nullptr,
  };

  SetServerRole(kPairA1, kRoleTypeSpecial);
  SetClientRole(kPairA1, kRoleTypeSpecial);
  EXPECT_EQ(BINDING_MANAGER_ADD_BINDING(manager_.get(), RemoteDevice(kDeviceA), &request), kEebusErrorOk);
}

TEST_F(BindingManagerEntriesTest, LetsADeviceDeleteItsBindingBetweenFeaturesWithTheSpecialRole) {
  SetServerRole(kPairA1, kRoleTypeSpecial);
  SetClientRole(kPairA1, kRoleTypeSpecial);
  AddEntries({kPairA1});

  const BindingManagementDeleteCallType request = {
      .client_address = ClientAddr(kPairA1),
      .server_address = ServerAddr(kPairA1),
  };

  EXPECT_EQ(BINDING_MANAGER_REMOVE_BINDING(manager_.get(), &request, RemoteDevice(kDeviceA)), kEebusErrorOk);

  const BindingDataPtr data = CreateData(kDeviceA);
  ExpectEntries(*data, {});
}
