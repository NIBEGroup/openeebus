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

#include "src/spine/device/device_remote.h"

#include <gtest/gtest.h>

#include "src/spine/api/device_interface.h"
#include "src/spine/api/device_remote_interface.h"
#include "src/spine/model/network_management_types.h"
#include "tests/src/memory_leak.inc"

// A remote device can send its detailed discovery data more than once. Each update
// must replace the previous device type and feature set without freeing either twice
// or leaking the old value.
TEST(DeviceRemoteUpdateDeviceTest, RepeatedDescriptionReplacesTypeAndFeatureSet) {
  DeviceRemoteObject* const device = DeviceRemoteCreate(nullptr, "ski", nullptr);
  ASSERT_NE(device, nullptr);

  const DeviceTypeType first_type                  = kDeviceTypeTypeEnergyManagementSystem;
  const NetworkManagementFeatureSetType first_set  = kNetworkManagementFeatureSetTypeSmart;
  NetworkManagementDeviceDescriptionDataType first = {};
  first.device_type                                = &first_type;
  first.network_feature_set                        = &first_set;
  DEVICE_REMOTE_UPDATE_DEVICE(device, &first);

  const DeviceTypeType second_type                  = kDeviceTypeTypeGeneric;
  const NetworkManagementFeatureSetType second_set  = kNetworkManagementFeatureSetTypeSimple;
  NetworkManagementDeviceDescriptionDataType second = {};
  second.device_type                                = &second_type;
  second.network_feature_set                        = &second_set;
  DEVICE_REMOTE_UPDATE_DEVICE(device, &second);

  ASSERT_NE(DEVICE_GET_DEVICE_TYPE(DEVICE_OBJECT(device)), nullptr);
  EXPECT_EQ(*DEVICE_GET_DEVICE_TYPE(DEVICE_OBJECT(device)), kDeviceTypeTypeGeneric);
  ASSERT_NE(DEVICE_GET_FEATURE_SET(DEVICE_OBJECT(device)), nullptr);
  EXPECT_EQ(*DEVICE_GET_FEATURE_SET(DEVICE_OBJECT(device)), kNetworkManagementFeatureSetTypeSimple);

  DeviceRemoteDelete(device);

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}
