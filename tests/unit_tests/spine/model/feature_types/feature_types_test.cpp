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
 * @brief Feature address received from a remote device.
 *
 * A feature address holds the address of its entity and the ID of the feature. The remote device can leave out any
 * part of it.
 */

#include <gtest/gtest.h>

#include "src/common/array_util.h"
#include "src/spine/model/feature_types.h"

namespace {

constexpr uint32_t kEntityId1 = 1;
constexpr uint32_t kEntityId2 = 2;
constexpr uint32_t kFeatureId = 3;

}  // namespace

class FeatureAddressIsValidTest : public ::testing::Test {
 protected:
  void SetUp() override {
    entity_ids_[0] = &kEntityId1;
    entity_ids_[1] = &kEntityId2;

    address_.entity      = entity_ids_;
    address_.entity_size = ARRAY_SIZE(entity_ids_);
    address_.feature     = &kFeatureId;
  }

  const uint32_t* entity_ids_[2] = {};
  FeatureAddressType address_    = {};
};

TEST_F(FeatureAddressIsValidTest, AcceptsACompleteAddress) {
  EXPECT_TRUE(FeatureAddressIsValid(&address_));
}

TEST_F(FeatureAddressIsValidTest, RejectsNoAddress) {
  EXPECT_FALSE(FeatureAddressIsValid(nullptr));
}

TEST_F(FeatureAddressIsValidTest, RejectsNoFeatureId) {
  address_.feature = nullptr;
  EXPECT_FALSE(FeatureAddressIsValid(&address_));
}

TEST_F(FeatureAddressIsValidTest, RejectsNoEntityIds) {
  address_.entity = nullptr;
  EXPECT_FALSE(FeatureAddressIsValid(&address_));
}

TEST_F(FeatureAddressIsValidTest, RejectsEmptyEntityIds) {
  address_.entity_size = 0;
  EXPECT_FALSE(FeatureAddressIsValid(&address_));
}

TEST_F(FeatureAddressIsValidTest, RejectsAMissingEntityId) {
  for (const uint32_t*& id : entity_ids_) {
    const uint32_t* const saved = id;

    id = nullptr;
    EXPECT_FALSE(FeatureAddressIsValid(&address_));
    id = saved;
  }
}
