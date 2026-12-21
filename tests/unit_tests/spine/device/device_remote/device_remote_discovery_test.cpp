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
 * @brief Entity and feature entries of a detailed discovery reply received from a remote device.
 *
 * The reply comes from the network: an entry can lack any of its elements. Such a reply must be rejected as a whole,
 * before anything is added to the remote device. Which elements make an entry incomplete is tested with
 * node_management_discovery_test: here one malformed entity and one malformed feature show that the check is applied.
 */

#include <gtest/gtest.h>

#include <cstring>
#include <optional>
#include <string>

#include "mocks/ship/ship_connection/data_writer_mock.h"
#include "src/common/array_util.h"
#include "src/common/eebus_malloc.h"
#include "src/spine/api/device_local_interface.h"
#include "src/spine/api/device_remote_interface.h"
#include "src/spine/model/node_management_types.h"
#include "tests/unit_tests/use_case/use_case_test_fixture.h"

using ::testing::_;
using ::testing::AnyNumber;

namespace {

// The SKI the fixture connects its remote device with
constexpr char kConnectedSki[] = "0123456789abcdefedcb0123456789abcdefedcb";

constexpr uint32_t kEntityId  = 1;
constexpr uint32_t kFeatureId = 1;

}  // namespace

class DeviceRemoteDiscoveryTest : public UseCaseTestFixture {
 protected:
  DeviceRemoteDiscoveryTest() : UseCaseTestFixture("HeatGenerationSystem", "HeatPump", "123456789") {}

  void SetUpUseCase() override {
    EXPECT_CALL(*data_write_mock_->gmock, WriteMessage(_, _, _)).Times(AnyNumber());

    entity_ids_[0]  = &kEntityId;
    entity_address_ = {nullptr, entity_ids_, ARRAY_SIZE(entity_ids_)};

    entity_description_.entity_address = &entity_address_;
    entity_description_.entity_type    = &entity_type_;

    feature_address_ = {nullptr, entity_ids_, ARRAY_SIZE(entity_ids_), &kFeatureId};

    feature_description_.feature_address = &feature_address_;
    feature_description_.feature_type    = &feature_type_;
    feature_description_.role            = &role_;

    entity_info_.description  = &entity_description_;
    feature_info_.description = &feature_description_;
  }

  void TearDownUseCase() override {}

  DeviceRemoteObject* GetRemoteDevice() {
    return DEVICE_LOCAL_GET_REMOTE_DEVICE_WITH_SKI(device_local_.get(), kConnectedSki);
  }

  /**
   * @brief Passes a reply with one entity entry and one feature entry to the remote device.
   * @param init True for the initial discovery, when the address of the remote device is not known yet
   * @return The added entities, nullptr if the remote device rejected the reply
   */
  const Vector* AddEntityAndFeatures(bool init = true) {
    const NodeManagementDetailedDiscoveryEntityInformationType* const entity_infos[]   = {&entity_info_};
    const NodeManagementDetailedDiscoveryFeatureInformationType* const feature_infos[] = {&feature_info_};

    NodeManagementDetailedDiscoveryDataType data = {};

    data.entity_information       = entity_infos;
    data.entity_information_size  = ARRAY_SIZE(entity_infos);
    data.feature_information      = feature_infos;
    data.feature_information_size = ARRAY_SIZE(feature_infos);

    return DEVICE_REMOTE_ADD_ENTITY_AND_FEATURES(GetRemoteDevice(), init, &data);
  }

  // The reply is complete until a test removes an element of it
  const uint32_t* entity_ids_[1]    = {};
  EntityAddressType entity_address_ = {};

  EntityTypeType entity_type_ = kEntityTypeTypeHeatPumpAppliance;

  NetworkManagementEntityDescriptionDataType entity_description_    = {};
  NodeManagementDetailedDiscoveryEntityInformationType entity_info_ = {};

  FeatureAddressType feature_address_ = {};
  FeatureTypeType feature_type_       = kFeatureTypeTypeLoadControl;

  RoleType role_ = kRoleTypeServer;

  NetworkManagementFeatureDescriptionDataType feature_description_    = {};
  NodeManagementDetailedDiscoveryFeatureInformationType feature_info_ = {};
};

TEST_F(DeviceRemoteDiscoveryTest, AcceptsACompleteReply) {
  const Vector* const entities = AddEntityAndFeatures();

  ASSERT_NE(entities, nullptr);
  EXPECT_EQ(VectorGetSize(entities), 1u);

  // The caller owns the vector
  VectorDestruct(const_cast<Vector*>(entities));
  EEBUS_FREE(const_cast<Vector*>(entities));
}

TEST_F(DeviceRemoteDiscoveryTest, RejectsAReplyWithAMalformedEntity) {
  entity_description_.entity_type = nullptr;

  EXPECT_EQ(AddEntityAndFeatures(), nullptr);
  EXPECT_EQ(DEVICE_REMOTE_GET_ENTITY(GetRemoteDevice(), entity_ids_, 1), nullptr);
}

// The entity of a reply with a bad feature entry must not stay in the remote device
TEST_F(DeviceRemoteDiscoveryTest, RejectsAReplyWithAMalformedFeature) {
  feature_info_.description = nullptr;

  EXPECT_EQ(AddEntityAndFeatures(), nullptr);
  EXPECT_EQ(DEVICE_REMOTE_GET_ENTITY(GetRemoteDevice(), entity_ids_, 1), nullptr);
}

// Once the address of the remote device is known, an entity of another device is not accepted
TEST_F(DeviceRemoteDiscoveryTest, RejectsAnEntityOfAnotherDevice) {
  const DeviceAddressType device_address = {"d:_i:12345_HeatPump"};

  NetworkManagementDeviceDescriptionDataType description = {};

  description.device_address = &device_address;
  DEVICE_REMOTE_UPDATE_DEVICE(GetRemoteDevice(), &description);

  entity_address_.device = "d:_i:67890_Other";

  EXPECT_EQ(AddEntityAndFeatures(false), nullptr);
  EXPECT_EQ(DEVICE_REMOTE_GET_ENTITY(GetRemoteDevice(), entity_ids_, 1), nullptr);
}

namespace {

// A detailed discovery reply of a remote device with one entity and one feature.
// The entity ID must be kEntityId. The elements the tests leave out are replaced by the placeholders.
constexpr char kDiscoveryReply[] = R"({
  "datagram": [
    {
      "header": [
        {"specificationVersion": "1.3.0"},
        {"addressSource": [{"device": "d:_n:Remote_123456789"}, {"entity": [0]}, {"feature": 0}]},
        {"addressDestination": [{"entity": [0]}, {"feature": 0}]},
        {"msgCounter": 2},
        {"msgCounterReference": 1},
        {"cmdClassifier": "reply"}
      ]
    },
    {
      "payload": [
        {"cmd": [[{"nodeManagementDetailedDiscoveryData": [
          {"specificationVersionList": [{"specificationVersion": ["1.3.0"]}]},
          {"deviceInformation": [{"description": [
            {"deviceAddress": [{"device": "d:_n:Remote_123456789"}]},
            {"deviceType": "EnergyManagementSystem"},
            {"networkFeatureSet": "simple"}
          ]}]},
          {"entityInformation": [[{"description": [
            {"entityAddress": [{"device": "d:_n:Remote_123456789"}, {"entity": [1]}]}@ENTITY_TYPE@
          ]}]]},
          {"featureInformation": [[{"description": [
            {"featureAddress": [{"device": "d:_n:Remote_123456789"}@FEATURE_ENTITY@, {"feature": 1}]},
            {"featureType": "LoadControl"}@FEATURE_ROLE@
          ]}]]}
        ]}]]}
      ]
    }
  ]
})";

constexpr char kEntityType[]    = R"(, {"entityType": "HeatPumpAppliance"})";
constexpr char kFeatureRole[]   = R"(, {"role": "server"})";
constexpr char kFeatureEntity[] = R"(, {"entity": [1]})";

std::string DiscoveryReply(const char* entity_type, const char* feature_role, const char* feature_entity) {
  std::string reply = kDiscoveryReply;

  reply.replace(reply.find("@ENTITY_TYPE@"), strlen("@ENTITY_TYPE@"), entity_type);
  reply.replace(reply.find("@FEATURE_ROLE@"), strlen("@FEATURE_ROLE@"), feature_role);
  reply.replace(reply.find("@FEATURE_ENTITY@"), strlen("@FEATURE_ENTITY@"), feature_entity);
  return reply;
}

}  // namespace

// The reply is handled as a whole: a malformed entry must not change anything of the remote device
class DeviceRemoteDiscoveryReplyTest : public UseCaseTestFixture {
 protected:
  DeviceRemoteDiscoveryReplyTest() : UseCaseTestFixture("HeatGenerationSystem", "HeatPump", "123456789") {}

  void SetUpUseCase() override {
    EXPECT_CALL(*data_write_mock_->gmock, WriteMessage(_, _, _)).Times(AnyNumber());
  }

  void TearDownUseCase() override {}

  DeviceRemoteObject* GetRemoteDevice() {
    return DEVICE_LOCAL_GET_REMOTE_DEVICE_WITH_SKI(device_local_.get(), kConnectedSki);
  }

  bool HasEntity(uint32_t id = kEntityId) {
    const uint32_t* const entity_ids[] = {&id};
    return DEVICE_REMOTE_GET_ENTITY(GetRemoteDevice(), entity_ids, ARRAY_SIZE(entity_ids)) != nullptr;
  }

  std::optional<DeviceTypeType> GetDeviceType() {
    const DeviceTypeType* const type = DEVICE_GET_DEVICE_TYPE(DEVICE_OBJECT(GetRemoteDevice()));
    return (type != nullptr) ? std::optional<DeviceTypeType>(*type) : std::nullopt;
  }
};

TEST_F(DeviceRemoteDiscoveryReplyTest, AcceptsACompleteReply) {
  ASSERT_EQ(GetDeviceType(), std::nullopt);

  HandleMessageResult(DiscoveryReply(kEntityType, kFeatureRole, kFeatureEntity).c_str());

  EXPECT_EQ(GetDeviceType(), kDeviceTypeTypeEnergyManagementSystem);
  EXPECT_TRUE(HasEntity());
}

TEST_F(DeviceRemoteDiscoveryReplyTest, KeepsTheDeviceWhenAnEntityIsMalformed) {
  ASSERT_EQ(GetDeviceType(), std::nullopt);

  HandleMessageResult(DiscoveryReply("", kFeatureRole, kFeatureEntity).c_str());

  EXPECT_EQ(GetDeviceType(), std::nullopt);
  EXPECT_FALSE(HasEntity());
}

TEST_F(DeviceRemoteDiscoveryReplyTest, KeepsTheDeviceWhenAFeatureIsMalformed) {
  ASSERT_EQ(GetDeviceType(), std::nullopt);

  HandleMessageResult(DiscoveryReply(kEntityType, "", kFeatureEntity).c_str());

  EXPECT_EQ(GetDeviceType(), std::nullopt);
  EXPECT_FALSE(HasEntity());
}

// The feature of the reply would be skipped silently if its address did not tell the entity it belongs to
TEST_F(DeviceRemoteDiscoveryReplyTest, KeepsTheDeviceWhenAFeatureHasNoEntity) {
  ASSERT_EQ(GetDeviceType(), std::nullopt);

  HandleMessageResult(DiscoveryReply(kEntityType, kFeatureRole, "").c_str());

  EXPECT_EQ(GetDeviceType(), std::nullopt);
  EXPECT_FALSE(HasEntity());
}
