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

#ifndef TESTS_UNIT_TESTS_SPINE_ENTRY_MANAGERS_ENTRY_MANAGER_FIXTURE_H_
#define TESTS_UNIT_TESTS_SPINE_ENTRY_MANAGERS_ENTRY_MANAGER_FIXTURE_H_

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "mocks/spine/device/device_local_mock.h"
#include "mocks/spine/device/device_remote_mock.h"
#include "mocks/spine/feature/feature_local_mock.h"
#include "mocks/spine/feature/feature_remote_mock.h"
#include "src/spine/events/events.h"
#include "src/spine/model/feature_types.h"

/** Feature address that is deleted automatically */
using FeatureAddressPtr = std::unique_ptr<FeatureAddressType, decltype(&FeatureAddressDelete)>;

/**
 * The test allocator (EEBUS_MALLOC is redirected to it by MEMORY_LEAKS_TEST) can be told to fail, and counts the
 * allocations that are still alive. These functions are defined in tests/unit_tests/memory_leak.inc, which
 * entry_manager_fixture.cpp includes; they are declared here for the test files, which must not include it.
 */

/**
 * @brief Makes test_malloc() fail after a given number of successful allocations, to test out-of-memory handling.
 *
 * Each successful allocation uses up one of the `count` allowed ones. Once none is left, every further allocation
 * returns nullptr until the failure is disabled or set again. Freeing memory is not affected.
 * The setting is shared by all threads and is protected by the same mutex as the allocation table.
 *
 * @param count Number of allocations that still succeed. 0 makes the next allocation fail, a negative value disables
 *        the failure (this is the initial state)
 */
void AllocatorFailAfter(int count);

/**
 * @brief Counts the allocations made with test_malloc() that have not been freed yet.
 *
 * Use it to find leaks, e.g. expect the same value before and after the code under test, or 0 at the end of a test.
 * The count is of allocations, not of bytes. It is protected by the same mutex as the allocation table.
 *
 * @return Number of live allocations
 */
size_t AllocatorLiveCount();

/**
 * Two remote devices ("A" and "B") and kPairCount feature pairs. A pair is a local server feature and a remote
 * client feature, which one binding or subscription entry connects. The pairs are meant to be added in the order
 * A, B, A, so that the container interleaves the devices.
 */
class EntryManagerFixture : public ::testing::Test {
 public:
  /** Remote device that owns the client feature of a pair */
  enum Device { kDeviceA, kDeviceB, kDeviceCount };

  /** The feature pairs. The owners are A, B, A (see kPairOwners in the .cpp): keep the names in step with them */
  enum Pair : size_t { kPairA1, kPairB, kPairA2, kPairCount };

 protected:
  void SetUp() override;
  void TearDown() override;

  DeviceLocalObject* LocalDevice() {
    return DEVICE_LOCAL_OBJECT(local_device_mock_.get());
  }
  DeviceRemoteObject* RemoteDevice(Device device) {
    return DEVICE_REMOTE_OBJECT(remote_device_mocks_[device].get());
  }

  /** @return Remote device that owns the client feature of the pair */
  Device OwnerOf(Pair pair) const {
    return pairs_[pair].client.owner;
  }

  const FeatureAddressType* ServerAddr(Pair pair) const {
    return pairs_[pair].server.addr.get();
  }
  const FeatureAddressType* ClientAddr(Pair pair) const {
    return pairs_[pair].client.addr.get();
  }

  /** Number of pairs that belong to the device */
  size_t EntriesOf(Device device) const;

  /** Changes the role of the local server feature (initially server) or of the remote client feature (initially
   * client) of a pair */
  void SetServerRole(Pair pair, RoleType role) {
    pairs_[pair].server.role = role;
  }
  void SetClientRole(Pair pair, RoleType role) {
    pairs_[pair].client.role = role;
  }

  std::unique_ptr<EventsManagerObject, decltype(&EventsManagerDelete)> events_manager_{nullptr, EventsManagerDelete};
  std::unique_ptr<DeviceLocalMock, decltype(&DeviceLocalMockDelete)> local_device_mock_{nullptr, DeviceLocalMockDelete};
  std::unique_ptr<DeviceRemoteMock, decltype(&DeviceRemoteMockDelete)> remote_device_mocks_[kDeviceCount]{
      {nullptr, DeviceRemoteMockDelete},
      {nullptr, DeviceRemoteMockDelete},
  };

 private:
  /** Local server feature */
  struct ServerFeature {
    RoleType role = kRoleTypeServer;
    FeatureAddressPtr addr{nullptr, FeatureAddressDelete};
    std::unique_ptr<FeatureLocalMock, decltype(&FeatureLocalMockDelete)> mock{nullptr, FeatureLocalMockDelete};
  };

  /** Remote client feature, with the device that owns it */
  struct ClientFeature {
    Device owner = kDeviceA;
    RoleType role = kRoleTypeClient;
    FeatureAddressPtr addr{nullptr, FeatureAddressDelete};
    std::unique_ptr<FeatureRemoteMock, decltype(&FeatureRemoteMockDelete)> mock{nullptr, FeatureRemoteMockDelete};
  };

  /** A local server feature and a remote client feature, connected by one entry. The mocks point into it: not movable
   */
  struct FeaturePair {
    ServerFeature server;
    ClientFeature client;
  };

  FeaturePair pairs_[kPairCount];

  FeatureLocalObject* FindServer(const FeatureAddressType* addr);
  FeatureRemoteObject* FindClient(const FeatureAddressType* addr);
};

#endif  // TESTS_UNIT_TESTS_SPINE_ENTRY_MANAGERS_ENTRY_MANAGER_FIXTURE_H_
