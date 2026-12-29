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
 * @brief Entity address received from a remote device.
 *
 * The address of an entity is a list of IDs. The remote device can leave out the list, send it empty or leave out any
 * of its IDs.
 */

#include <gtest/gtest.h>

#include "src/common/array_util.h"
#include "src/spine/model/entity_types.h"

namespace {

constexpr uint32_t kEntityId1 = 1;
constexpr uint32_t kEntityId2 = 2;

}  // namespace

class EntityAddressIsValidTest : public ::testing::Test {
 protected:
  void SetUp() override {
    entity_ids_[0] = &kEntityId1;
    entity_ids_[1] = &kEntityId2;

    address_.entity      = entity_ids_;
    address_.entity_size = ARRAY_SIZE(entity_ids_);
  }

  const uint32_t* entity_ids_[2] = {};
  EntityAddressType address_     = {};
};

TEST_F(EntityAddressIsValidTest, AcceptsACompleteAddress) {
  EXPECT_TRUE(EntityAddressIsValid(&address_));
}

TEST_F(EntityAddressIsValidTest, AcceptsAnAddressWithADevice) {
  address_.device = "d:_n:Remote_123456789";
  EXPECT_TRUE(EntityAddressIsValid(&address_));
}

TEST_F(EntityAddressIsValidTest, RejectsNoAddress) {
  EXPECT_FALSE(EntityAddressIsValid(nullptr));
}

TEST_F(EntityAddressIsValidTest, RejectsNoIds) {
  address_.entity = nullptr;
  EXPECT_FALSE(EntityAddressIsValid(&address_));
}

TEST_F(EntityAddressIsValidTest, RejectsEmptyIds) {
  address_.entity_size = 0;
  EXPECT_FALSE(EntityAddressIsValid(&address_));
}

// Whichever ID is missing, the address is incomplete
TEST_F(EntityAddressIsValidTest, RejectsAMissingId) {
  for (const uint32_t*& id : entity_ids_) {
    const uint32_t* const saved = id;

    id = nullptr;
    EXPECT_FALSE(EntityAddressIsValid(&address_));
    id = saved;
  }
}
