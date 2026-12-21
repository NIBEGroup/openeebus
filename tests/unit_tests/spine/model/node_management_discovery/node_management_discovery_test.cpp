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
 * @brief Validation of the entity and feature entries of a detailed discovery reply.
 *
 * The reply comes from a remote device: an entry can lack any of its elements.
 */

#include <gtest/gtest.h>

#include "src/common/array_util.h"
#include "src/spine/model/node_management_types.h"

namespace {

constexpr uint32_t kEntityId1 = 1;
constexpr uint32_t kEntityId2 = 2;
constexpr uint32_t kFeatureId = 3;

}  // namespace

class DiscoveryEntityInformationTest : public ::testing::Test {
 protected:
  void SetUp() override {
    entity_ids_[0] = &kEntityId1;
    entity_ids_[1] = &kEntityId2;

    entity_address_.entity      = entity_ids_;
    entity_address_.entity_size = ARRAY_SIZE(entity_ids_);

    description_.entity_address = &entity_address_;
    description_.entity_type    = &entity_type_;

    entity_info_.description = &description_;
  }

  bool IsValid() const {
    return NodeManagementDetailedDiscoveryEntityInformationIsValid(&entity_info_);
  }

  const uint32_t* entity_ids_[2]    = {};
  EntityAddressType entity_address_ = {};

  EntityTypeType entity_type_ = kEntityTypeTypeHeatPumpAppliance;

  NetworkManagementEntityDescriptionDataType description_           = {};
  NodeManagementDetailedDiscoveryEntityInformationType entity_info_ = {};
};

TEST_F(DiscoveryEntityInformationTest, AcceptsACompleteEntry) {
  EXPECT_TRUE(IsValid());
}

TEST_F(DiscoveryEntityInformationTest, RejectsNoEntry) {
  EXPECT_FALSE(NodeManagementDetailedDiscoveryEntityInformationIsValid(nullptr));
}

TEST_F(DiscoveryEntityInformationTest, RejectsNoDescription) {
  entity_info_.description = nullptr;
  EXPECT_FALSE(IsValid());
}

TEST_F(DiscoveryEntityInformationTest, RejectsNoEntityType) {
  description_.entity_type = nullptr;
  EXPECT_FALSE(IsValid());
}

TEST_F(DiscoveryEntityInformationTest, RejectsNoEntityAddress) {
  description_.entity_address = nullptr;
  EXPECT_FALSE(IsValid());
}

// What makes an address valid is tested with the address model
TEST_F(DiscoveryEntityInformationTest, RejectsAnInvalidEntityAddress) {
  entity_address_.entity_size = 0;
  EXPECT_FALSE(IsValid());
}

class DiscoveryFeatureInformationTest : public ::testing::Test {
 protected:
  void SetUp() override {
    entity_ids_[0] = &kEntityId1;
    entity_ids_[1] = &kEntityId2;

    feature_address_.entity      = entity_ids_;
    feature_address_.entity_size = ARRAY_SIZE(entity_ids_);
    feature_address_.feature     = &kFeatureId;

    description_.feature_address = &feature_address_;
    description_.feature_type    = &feature_type_;
    description_.role            = &role_;

    feature_info_.description = &description_;
  }

  bool IsValid() const {
    return NodeManagementDetailedDiscoveryFeatureInformationIsValid(&feature_info_);
  }

  const uint32_t* entity_ids_[2]      = {};
  FeatureAddressType feature_address_ = {};
  FeatureTypeType feature_type_       = kFeatureTypeTypeLoadControl;

  RoleType role_ = kRoleTypeServer;

  NetworkManagementFeatureDescriptionDataType description_            = {};
  NodeManagementDetailedDiscoveryFeatureInformationType feature_info_ = {};
};

TEST_F(DiscoveryFeatureInformationTest, AcceptsACompleteEntry) {
  EXPECT_TRUE(IsValid());
}

TEST_F(DiscoveryFeatureInformationTest, RejectsNoEntry) {
  EXPECT_FALSE(NodeManagementDetailedDiscoveryFeatureInformationIsValid(nullptr));
}

TEST_F(DiscoveryFeatureInformationTest, RejectsNoDescription) {
  feature_info_.description = nullptr;
  EXPECT_FALSE(IsValid());
}

TEST_F(DiscoveryFeatureInformationTest, RejectsNoFeatureAddress) {
  description_.feature_address = nullptr;
  EXPECT_FALSE(IsValid());
}

TEST_F(DiscoveryFeatureInformationTest, RejectsAnInvalidFeatureAddress) {
  feature_address_.entity_size = 0;
  EXPECT_FALSE(IsValid());
}

TEST_F(DiscoveryFeatureInformationTest, RejectsNoFeatureType) {
  description_.feature_type = nullptr;
  EXPECT_FALSE(IsValid());
}

TEST_F(DiscoveryFeatureInformationTest, RejectsNoRole) {
  description_.role = nullptr;
  EXPECT_FALSE(IsValid());
}

class DiscoveryDataTest : public ::testing::Test {
 protected:
  void SetUp() override {
    entity_address_ = {nullptr, entity_ids_, ARRAY_SIZE(entity_ids_)};
    entity_ids_[0]  = &kEntityId1;

    entity_description_.entity_address = &entity_address_;
    entity_description_.entity_type    = &entity_type_;
    entity_info_.description           = &entity_description_;

    feature_address_.entity              = entity_ids_;
    feature_address_.entity_size         = ARRAY_SIZE(entity_ids_);
    feature_address_.feature             = &kFeatureId;
    feature_description_.feature_address = &feature_address_;
    feature_description_.feature_type    = &feature_type_;
    feature_description_.role            = &role_;
    feature_info_.description            = &feature_description_;

    entities_[0] = &entity_info_;
    entities_[1] = &entity_info_;
    features_[0] = &feature_info_;
    features_[1] = &feature_info_;

    data_.entity_information       = entities_;
    data_.entity_information_size  = ARRAY_SIZE(entities_);
    data_.feature_information      = features_;
    data_.feature_information_size = ARRAY_SIZE(features_);
  }

  bool IsValid() const {
    return NodeManagementDetailedDiscoveryDataIsValid(&data_);
  }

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

  const NodeManagementDetailedDiscoveryEntityInformationType* entities_[2]  = {};
  const NodeManagementDetailedDiscoveryFeatureInformationType* features_[2] = {};
  NodeManagementDetailedDiscoveryDataType data_                             = {};
};

TEST_F(DiscoveryDataTest, AcceptsCompleteEntries) {
  EXPECT_TRUE(IsValid());
}

TEST_F(DiscoveryDataTest, AcceptsAReplyWithoutEntries) {
  data_ = {};
  EXPECT_TRUE(IsValid());
}

TEST_F(DiscoveryDataTest, RejectsNoData) {
  EXPECT_FALSE(NodeManagementDetailedDiscoveryDataIsValid(nullptr));
}

TEST_F(DiscoveryDataTest, RejectsEntitiesDeclaredButNotPresent) {
  data_.entity_information = nullptr;
  EXPECT_FALSE(IsValid());
}

TEST_F(DiscoveryDataTest, RejectsFeaturesDeclaredButNotPresent) {
  data_.feature_information = nullptr;
  EXPECT_FALSE(IsValid());
}

// Whichever entry is malformed, the whole reply is rejected
TEST_F(DiscoveryDataTest, RejectsAnAbsentEntityEntry) {
  for (const auto*& entity : entities_) {
    const auto* const saved = entity;

    entity = nullptr;
    EXPECT_FALSE(IsValid());
    entity = saved;
  }
}

TEST_F(DiscoveryDataTest, RejectsAnAbsentFeatureEntry) {
  for (const auto*& feature : features_) {
    const auto* const saved = feature;

    feature = nullptr;
    EXPECT_FALSE(IsValid());
    feature = saved;
  }
}

TEST_F(DiscoveryDataTest, RejectsAnIncompleteEntityAfterACompleteOne) {
  NodeManagementDetailedDiscoveryEntityInformationType incomplete = {};

  entities_[1] = &incomplete;

  EXPECT_FALSE(IsValid());
}

TEST_F(DiscoveryDataTest, RejectsAnIncompleteFeatureAfterACompleteOne) {
  NodeManagementDetailedDiscoveryFeatureInformationType incomplete = {};

  features_[1] = &incomplete;

  EXPECT_FALSE(IsValid());
}
