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
#include "tests/unit_tests/ship/ship_pairing/ship_pairing_test_suite.h"

#include <memory>

#include "src/ship/ship_pairing/ship_pairing_ring_buffer.h"
#include "tests/unit_tests/mocks/ship/ship_pairing/ship_pairing_ring_buffer_mock.h"

class ShipPairingRingBufferTest : public ShipPairingTestSuite {
 protected:
  void SetUp() override {
    ring.reset(ShipPairingRingBufferCreate());
    ASSERT_NE(ring, nullptr);
    entry.alg    = SHIP_PAIRING_ALG_HMAC_SHA256;
    entry.digest = ANNEX_A_DIGEST;
  }

  void TearDown() override {
    ring.reset();
    ShipPairingTestSuite::TearDown();
  }

  ShipPairingRingBuffer Snapshot() const {
    ShipPairingRingBuffer state{};
    SHIP_PAIRING_RING_BUFFER_COPY_TO(ring.get(), &state);
    return state;
  }

  std::unique_ptr<ShipPairingRingBufferObject, decltype(&ShipPairingRingBufferDelete)> ring{
      nullptr,
      ShipPairingRingBufferDelete
  };
  ShipPairingEntry entry{};
};

TEST_F(ShipPairingRingBufferTest, StartsEmpty) {
  const auto state = Snapshot();
  EXPECT_EQ(state.next, 0);
  for (const auto& slot : state.entries) {
    EXPECT_EQ(slot.alg[0], '\0');
    EXPECT_EQ(slot.digest[0], '\0');
  }

  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(ring.get()));
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry));
}

TEST_F(ShipPairingRingBufferTest, RestoresAnEmptyRingWithOneBasedStorageIndex) {
  ShipPairingRingBuffer saved{};
  saved.next = 1;
  ASSERT_TRUE(SHIP_PAIRING_RING_BUFFER_COPY_FROM(ring.get(), &saved));
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(ring.get()));
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  const auto state = Snapshot();
  EXPECT_EQ(state.next, 2);
  EXPECT_STREQ(state.entries[0].digest, ANNEX_A_DIGEST);
}

TEST_F(ShipPairingRingBufferTest, MatchesBothAlgorithmAndDigest) {
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry));
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(ring.get()));

  auto other = entry;
  other.alg  = "other";
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &other));
  other        = entry;
  other.digest = "0" ANNEX_A_DIGEST;
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &other));
}

TEST_F(ShipPairingRingBufferTest, WrapsAndEvictsOnlyTheOldestDigest) {
  const auto oldest = entry;
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &oldest);

  // Fill the remaining slots with distinct digests.
  std::string digest = ANNEX_A_DIGEST;
  for (size_t i = 1; i < SHIP_PAIRING_RING_BUFFER_SIZE; ++i) {
    digest[0]    = '0' + i;
    entry.digest = digest.c_str();
    SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  }

  EXPECT_EQ(Snapshot().next, 1);
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(ring.get()));
  ASSERT_TRUE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &oldest));

  // The next write replaces only the oldest entry.
  digest[0]    = '0';
  entry.digest = digest.c_str();
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  EXPECT_EQ(Snapshot().next, 2);
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &oldest));
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry));

  for (size_t i = 1; i < SHIP_PAIRING_RING_BUFFER_SIZE; ++i) {
    digest[0]    = '0' + i;
    entry.digest = digest.c_str();
    EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry)) << "Missing retained digest " << i;
  }
}

TEST_F(ShipPairingRingBufferTest, RestoresAnIndependentCopyAndResumesAtTheSavedIndex) {
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  auto saved = Snapshot();
  const ShipPairingRingBuffer empty{};
  ASSERT_TRUE(SHIP_PAIRING_RING_BUFFER_COPY_FROM(ring.get(), &empty));
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry));
  ASSERT_TRUE(SHIP_PAIRING_RING_BUFFER_COPY_FROM(ring.get(), &saved));
  saved = {};
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(ring.get()));
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry));

  std::string digest = ANNEX_A_DIGEST;

  digest[0]    = '0';
  entry.digest = digest.c_str();
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  const auto state = Snapshot();
  EXPECT_EQ(state.next, 3);
  EXPECT_STREQ(state.entries[0].digest, ANNEX_A_DIGEST);
  EXPECT_STREQ(state.entries[1].digest, digest.c_str());
}

TEST_F(ShipPairingRingBufferTest, ChecksTheLastSlotWhenTheNextIndexIsOne) {
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  auto saved = Snapshot();
  saved.next = 1;
  ASSERT_TRUE(SHIP_PAIRING_RING_BUFFER_COPY_FROM(ring.get(), &saved));
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(ring.get()));
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry));

  saved.entries[SHIP_PAIRING_RING_BUFFER_SIZE - 1] = saved.entries[0];
  ASSERT_TRUE(SHIP_PAIRING_RING_BUFFER_COPY_FROM(ring.get(), &saved));
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(ring.get()));
}

TEST_F(ShipPairingRingBufferTest, IgnoresNullArgumentsWithoutLosingHistory) {
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), nullptr);
  SHIP_PAIRING_RING_BUFFER_COPY_TO(ring.get(), nullptr);
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_COPY_FROM(ring.get(), nullptr));
  EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), nullptr));
  EXPECT_TRUE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry));
  EXPECT_EQ(Snapshot().next, 2);
}

TEST_F(ShipPairingRingBufferTest, DiscardsEntireReplayHistoryOnMalformedEntry) {
  SHIP_PAIRING_RING_BUFFER_ADD(ring.get(), &entry);
  const auto valid = Snapshot();

  const auto expect_rejected = [&](const ShipPairingRingBuffer& damaged, const char* reason) {
    ASSERT_TRUE(SHIP_PAIRING_RING_BUFFER_COPY_FROM(ring.get(), &valid)) << reason;
    EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_COPY_FROM(ring.get(), &damaged)) << reason;
    EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_HAS_CURRENT_ENTRY(ring.get())) << reason;
    EXPECT_FALSE(SHIP_PAIRING_RING_BUFFER_CONTAINS(ring.get(), &entry)) << reason;
    EXPECT_EQ(Snapshot().next, 0) << reason;
  };

  auto damaged = valid;
  damaged.next = SHIP_PAIRING_RING_BUFFER_SIZE + 1;
  expect_rejected(damaged, "index out of range");
  damaged     = valid;
  auto& last  = damaged.entries[SHIP_PAIRING_RING_BUFFER_SIZE - 1];
  last.alg[0] = 'X';
  expect_rejected(damaged, "algorithm without a digest");
  last        = valid.entries[0];
  last.alg[0] = 'X';
  expect_rejected(damaged, "unsupported algorithm");

  last           = valid.entries[0];
  last.digest[0] = 'a';
  expect_rejected(damaged, "lowercase digest");

  last.digest[0] = 'G';
  expect_rejected(damaged, "non-hexadecimal digest");

  last.digest[0] = '\0';
  expect_rejected(damaged, "empty digest with an algorithm");

  last = valid.entries[0];

  last.digest[sizeof(last.digest) - 1] = 'A';
  expect_rejected(damaged, "unterminated digest");
}

TEST_F(ShipPairingTestSuite, DoesNotInsertAReplayAgain) {
  Evaluator evaluator;
  ASSERT_NE(evaluator.Get(), nullptr);
  evaluator.SetAnnexASecret();
  const auto entry = AnnexAEntry();
  ASSERT_NE(entry, nullptr);

  auto* const mock = ShipPairingRingBufferMockCreate();
  ASSERT_NE(mock, nullptr);
  auto& ring = SHIP_PAIRING(evaluator.Get())->ring_buffer;
  ShipPairingRingBufferDelete(ring);
  ring = SHIP_PAIRING_RING_BUFFER_OBJECT(mock);

  EXPECT_CALL(*mock->gmock, Contains(ring, entry.get())).WillOnce(testing::Return(true));
  EXPECT_CALL(*mock->gmock, Add(testing::_, testing::_)).Times(0);
  EXPECT_CALL(*mock->gmock, Destruct(ring));
  EXPECT_EQ(SHIP_PAIRING_EVALUATE(evaluator.Get(), entry.get()), kShipPairingResultAlreadySeen);
}
