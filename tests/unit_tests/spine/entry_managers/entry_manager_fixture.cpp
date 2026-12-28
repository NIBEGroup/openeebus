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

#include "tests/unit_tests/spine/entry_managers/entry_manager_fixture.h"

#include <iterator>

#include "src/common/eebus_data/eebus_data.h"
#include "src/common/eebus_malloc.h"
#include "src/spine/model/model.h"
#include "tests/unit_tests/memory_leak.inc"

using ::testing::_;
using ::testing::Invoke;
using ::testing::Return;

#define LOCAL_DEVICE_ADDR "d:_i:1_LocalDevice"
#define REMOTE_DEVICE_A_ADDR "d:_n:RemoteA"
#define REMOTE_DEVICE_B_ADDR "d:_n:RemoteB"

static constexpr const char* kLocalDeviceAddr = LOCAL_DEVICE_ADDR;
static constexpr const char* kRemoteSkis[]
    = {"0123456789abcdef0123456789abcdef01234567", "fedcba9876543210fedcba9876543210fedcba98"};
static constexpr const char* kRemoteAddrs[] = {REMOTE_DEVICE_A_ADDR, REMOTE_DEVICE_B_ADDR};

static_assert(std::size(kRemoteSkis) == EntryManagerFixture::kDeviceCount, "one SKI per remote device");
static_assert(std::size(kRemoteAddrs) == EntryManagerFixture::kDeviceCount, "one address per remote device");

/** A feature pair as JSON: the remote device that owns the client feature, and the addresses of both features */
struct FeaturePairJson {
  EntryManagerFixture::Device owner;
  const char* server_json;
  const char* client_json;
};

// The server features are numbered 1.., the client ones 11..
static constexpr FeaturePairJson kFeaturePairsJson[] = {
    {EntryManagerFixture::kDeviceA,
     R"({"address": [{"device": ")" LOCAL_DEVICE_ADDR R"("}, {"entity": [1]}, {"feature": 1}]})",
     R"({"address": [{"device": ")" REMOTE_DEVICE_A_ADDR R"("}, {"entity": [1]}, {"feature": 11}]})"},
    {EntryManagerFixture::kDeviceB,
     R"({"address": [{"device": ")" LOCAL_DEVICE_ADDR R"("}, {"entity": [1]}, {"feature": 2}]})",
     R"({"address": [{"device": ")" REMOTE_DEVICE_B_ADDR R"("}, {"entity": [1]}, {"feature": 12}]})"},
    {EntryManagerFixture::kDeviceA,
     R"({"address": [{"device": ")" LOCAL_DEVICE_ADDR R"("}, {"entity": [1]}, {"feature": 3}]})",
     R"({"address": [{"device": ")" REMOTE_DEVICE_A_ADDR R"("}, {"entity": [1]}, {"feature": 13}]})"},
};

static_assert(std::size(kFeaturePairsJson) == EntryManagerFixture::kPairCount, "one JSON entry per pair");

/** Parses a feature address from its JSON representation */
static FeatureAddressPtr ParseAddress(const char* json) {
  const EebusDataCfg cfg = EEBUS_DATA_SEQUENCE_ROOT("address", FeatureAddressType, ModelGetFeatureAddressCfg());
  return FeatureAddressPtr{static_cast<FeatureAddressType*>(EEBUS_DATA_PARSE(&cfg, json)), FeatureAddressDelete};
}

void EntryManagerFixture::SetUp() {
  AllocatorFailAfter(-1);
  ::testing::GMOCK_FLAG(verbose) = "error";  // The mocks' Destruct() calls are not of interest

  events_manager_.reset(EventsManagerCreate());
  local_device_mock_.reset(DeviceLocalMockCreate());
  EXPECT_CALL(*local_device_mock_->gmock, GetEventsManager(_)).WillRepeatedly(Return(events_manager_.get()));
  EXPECT_CALL(*local_device_mock_->gmock, GetAddress(_)).WillRepeatedly(Return(kLocalDeviceAddr));
  EXPECT_CALL(*local_device_mock_->gmock, GetFeatureWithAddress(_, _))
      .WillRepeatedly(Invoke([this](const DeviceLocalObject*, const FeatureAddressType* addr) {
        return FindServer(addr);
      }));

  for (size_t d = 0; d < kDeviceCount; ++d) {
    remote_device_mocks_[d].reset(DeviceRemoteMockCreate());
    EXPECT_CALL(*remote_device_mocks_[d]->gmock, GetSki(_)).WillRepeatedly(Return(kRemoteSkis[d]));
    EXPECT_CALL(*remote_device_mocks_[d]->gmock, GetAddress(_)).WillRepeatedly(Return(kRemoteAddrs[d]));
    EXPECT_CALL(*remote_device_mocks_[d]->gmock, GetFeatureWithAddress(_, _))
        .WillRepeatedly(Invoke([this](const DeviceRemoteObject*, const FeatureAddressType* addr) {
          return FindClient(addr);
        }));
  }

  for (size_t i = 0; i < kPairCount; ++i) {
    FeaturePair& pair = pairs_[i];

    pair.server.addr = ParseAddress(kFeaturePairsJson[i].server_json);
    ASSERT_NE(pair.server.addr, nullptr) << "pair " << i;

    pair.server.mock.reset(FeatureLocalMockCreate());
    EXPECT_CALL(*pair.server.mock->gmock, GetAddress(_)).WillRepeatedly(Return(pair.server.addr.get()));
    EXPECT_CALL(*pair.server.mock->gmock, GetRole(_)).WillRepeatedly(Invoke([&pair](const FeatureObject*) {
      return pair.server.role;
    }));

    pair.client.owner = kFeaturePairsJson[i].owner;
    pair.client.addr  = ParseAddress(kFeaturePairsJson[i].client_json);
    ASSERT_NE(pair.client.addr, nullptr) << "pair " << i;

    pair.client.mock.reset(FeatureRemoteMockCreate());
    EXPECT_CALL(*pair.client.mock->gmock, GetAddress(_)).WillRepeatedly(Return(pair.client.addr.get()));
    EXPECT_CALL(*pair.client.mock->gmock, GetRole(_)).WillRepeatedly(Invoke([&pair](const FeatureObject*) {
      return pair.client.role;
    }));
    EXPECT_CALL(*pair.client.mock->gmock, GetDevice(_)).WillRepeatedly(Return(RemoteDevice(pair.client.owner)));
    EXPECT_CALL(*pair.client.mock->gmock, GetEntity(_)).WillRepeatedly(Return(nullptr));
  }
}

void EntryManagerFixture::TearDown() {
  for (FeaturePair& pair : pairs_) {
    pair.client.mock.reset();
    pair.client.addr.reset();
    pair.server.mock.reset();
    pair.server.addr.reset();
  }

  for (auto& d : remote_device_mocks_) {
    d.reset();
  }

  local_device_mock_.reset();
  events_manager_.reset();
  AllocatorFailAfter(-1);
}

size_t EntryManagerFixture::EntriesOf(Device device) const {
  size_t n = 0;
  for (const FeaturePair& pair : pairs_) {
    if (pair.client.owner == device) {
      ++n;
    }
  }

  return n;
}

FeatureLocalObject* EntryManagerFixture::FindServer(const FeatureAddressType* addr) {
  for (FeaturePair& pair : pairs_) {
    if (FeatureAddressCompare(addr, pair.server.addr.get())) {
      return FEATURE_LOCAL_OBJECT(pair.server.mock.get());
    }
  }

  return nullptr;
}

FeatureRemoteObject* EntryManagerFixture::FindClient(const FeatureAddressType* addr) {
  for (FeaturePair& pair : pairs_) {
    if (FeatureAddressCompare(addr, pair.client.addr.get())) {
      return FEATURE_REMOTE_OBJECT(pair.client.mock.get());
    }
  }

  return nullptr;
}
