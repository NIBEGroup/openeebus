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
 * @brief Update of a remote device from the device description of a detailed discovery reply.
 *
 * A remote device sends the reply again, e.g. when it is reconnected or its configuration changes. The fields that
 * were stored from the earlier reply must be replaced without freeing any of them twice or leaking them.
 */

#include <gtest/gtest.h>

#include <optional>

#include "mocks/ship/ship_connection/data_writer_mock.h"
#include "src/spine/api/device_local_interface.h"
#include "src/spine/api/device_remote_interface.h"
#include "src/spine/model/network_management_types.h"
#include "tests/unit_tests/use_case/use_case_test_fixture.h"

// Defined in tests/unit_tests/memory_leak.inc, which the fixture includes
size_t AllocatorLiveCount();

using ::testing::_;
using ::testing::AnyNumber;

namespace {

// The SKI the fixture connects its remote device with
constexpr char kConnectedSki[] = "0123456789abcdefedcb0123456789abcdefedcb";

}  // namespace

class DeviceRemoteUpdateTest : public UseCaseTestFixture {
 protected:
  DeviceRemoteUpdateTest() : UseCaseTestFixture("HeatGenerationSystem", "HeatPump", "123456789") {}

  void SetUpUseCase() override {
    // The messages the device sends to the remote one are not of interest
    EXPECT_CALL(*data_write_mock_->gmock, WriteMessage(_, _, _)).Times(AnyNumber());
  }

  void TearDownUseCase() override {}

  DeviceRemoteObject* GetRemoteDevice() {
    return DEVICE_LOCAL_GET_REMOTE_DEVICE_WITH_SKI(device_local_.get(), kConnectedSki);
  }

  /**
   * @brief Updates the remote device from a device description that has the given elements.
   * @param device_type Value of "deviceType", std::nullopt to leave the element out
   * @param feature_set Value of "networkFeatureSet", std::nullopt to leave the element out
   */
  void Update(std::optional<DeviceTypeType> device_type, std::optional<NetworkManagementFeatureSetType> feature_set) {
    NetworkManagementDeviceDescriptionDataType description = {};

    description.device_type         = device_type ? &*device_type : nullptr;
    description.network_feature_set = feature_set ? &*feature_set : nullptr;

    DEVICE_REMOTE_UPDATE_DEVICE(GetRemoteDevice(), &description);
  }

  std::optional<DeviceTypeType> GetDeviceType() {
    const DeviceTypeType* const type = DEVICE_GET_DEVICE_TYPE(DEVICE_OBJECT(GetRemoteDevice()));
    return (type != nullptr) ? std::optional<DeviceTypeType>(*type) : std::nullopt;
  }

  std::optional<NetworkManagementFeatureSetType> GetFeatureSet() {
    const NetworkManagementFeatureSetType* const feature_set = DEVICE_GET_FEATURE_SET(DEVICE_OBJECT(GetRemoteDevice()));
    return (feature_set != nullptr) ? std::optional<NetworkManagementFeatureSetType>(*feature_set) : std::nullopt;
  }

  static constexpr DeviceTypeType kHeatGenerationSystemType          = kDeviceTypeTypeHeatgenerationSystem;
  static constexpr DeviceTypeType kEnergyManagementSystemType        = kDeviceTypeTypeEnergyManagementSystem;
  static constexpr NetworkManagementFeatureSetType kSmartFeatureSet  = kNetworkManagementFeatureSetTypeSmart;
  static constexpr NetworkManagementFeatureSetType kSimpleFeatureSet = kNetworkManagementFeatureSetTypeSimple;
};

TEST_F(DeviceRemoteUpdateTest, StoresTheTypeAndTheFeatureSet) {
  Update(kHeatGenerationSystemType, kSmartFeatureSet);

  EXPECT_EQ(GetDeviceType(), kHeatGenerationSystemType);
  EXPECT_EQ(GetFeatureSet(), kSmartFeatureSet);
}

// The second reply carries both elements again: each stored value is replaced and freed once
TEST_F(DeviceRemoteUpdateTest, ReplacesTheTypeAndTheFeatureSetOfARepeatedReply) {
  Update(kHeatGenerationSystemType, kSmartFeatureSet);
  Update(kEnergyManagementSystemType, kSimpleFeatureSet);

  EXPECT_EQ(GetDeviceType(), kEnergyManagementSystemType);
  EXPECT_EQ(GetFeatureSet(), kSimpleFeatureSet);
}

// A reply with the type only must leave the stored feature set alone: it is freed with the device later
TEST_F(DeviceRemoteUpdateTest, KeepsTheFeatureSetWhenOnlyTheTypeIsRepeated) {
  Update(kHeatGenerationSystemType, kSmartFeatureSet);
  Update(kEnergyManagementSystemType, std::nullopt);

  EXPECT_EQ(GetDeviceType(), kEnergyManagementSystemType);
  EXPECT_EQ(GetFeatureSet(), kSmartFeatureSet);
}

TEST_F(DeviceRemoteUpdateTest, KeepsTheTypeWhenOnlyTheFeatureSetIsRepeated) {
  Update(kHeatGenerationSystemType, kSmartFeatureSet);
  Update(std::nullopt, kSimpleFeatureSet);

  EXPECT_EQ(GetDeviceType(), kHeatGenerationSystemType);
  EXPECT_EQ(GetFeatureSet(), kSimpleFeatureSet);
}

// Repeating the reply must not leave the replaced values behind: the fixture checks for leaks when the test ends
TEST_F(DeviceRemoteUpdateTest, DoesNotLeakTheReplacedValues) {
  Update(kHeatGenerationSystemType, kSmartFeatureSet);
  const size_t live = AllocatorLiveCount();

  for (int i = 0; i < 10; ++i) {
    Update(kEnergyManagementSystemType, kSimpleFeatureSet);
  }

  EXPECT_EQ(AllocatorLiveCount(), live);
}
