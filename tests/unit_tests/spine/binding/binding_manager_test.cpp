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
