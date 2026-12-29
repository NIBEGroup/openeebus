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
 * @brief Unit tests of the entry list of ShipMdns, with a platform implementation that does nothing
 */
#include "src/ship/mdns/ship_mdns.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "src/common/eebus_device_info.h"
#include "src/ship/api/ship_pairing_entry.h"
#include "src/ship/mdns/ship_mdns_impl.h"
#include "tests/unit_tests/memory_leak.inc"
#include "tests/unit_tests/mocks/ship/mdns/ship_mdns_impl_mock.h"

using ::testing::_;
using ::testing::AllOf;
using ::testing::Eq;
using ::testing::Field;
using ::testing::InSequence;
using ::testing::Matcher;
using ::testing::Pointee;
using ::testing::ResultOf;
using ::testing::Return;
using ::testing::StrEq;

namespace {

// The platform part of the ShipMdns under test, created by ShipMdns itself through ShipMdnsImplCreate(). It is owned
// by ShipMdns and deleted with it
ShipMdnsImplMock* mdns_impl_mock = nullptr;

}  // namespace

ShipMdnsImplObject* ShipMdnsImplCreate(ShipMdns*) {
  mdns_impl_mock = ShipMdnsImplMockCreate();
  return SHIP_MDNS_IMPL_OBJECT(mdns_impl_mock);
}

namespace {

class ShipMdnsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    EebusDeviceInfo* const info
        = EebusDeviceInfoCreate("HeatPump", "Vendor", "Brand", "Model", "123456789", "Vendor-HeatPump-123456789");
    mdns_ = ShipMdnsCreate("0000000000000000000000000000000000000000", info, "Service", 4711, nullptr, nullptr);
    EebusDeviceInfoDelete(info);
    ASSERT_NE(mdns_, nullptr);
    ASSERT_NE(mdns_impl_mock, nullptr);

    // ShipMdns stops its platform part once and destructs it when it is deleted
    EXPECT_CALL(*mdns_impl_mock->gmock, Stop(_));
    EXPECT_CALL(*mdns_impl_mock->gmock, Destruct(_));

    // Stop() stops the pairing browse whether it is on or not
    EXPECT_CALL(*mdns_impl_mock->gmock, StopPairingBrowse(_)).Times(::testing::AnyNumber());
  }

  void TearDown() override {
    MdnsDelete(mdns_);
    mdns_          = nullptr;
    mdns_impl_mock = nullptr;

    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }

  ShipMdns* Mdns() const {
    return reinterpret_cast<ShipMdns*>(mdns_);
  }

  // A valid entry of a peer: name, host, port and the mandatory SHIP TXT items
  static MdnsEntry* MakeEntry(const std::string& name, const std::string& ski) {
    MdnsEntry* const entry = MdnsEntryCreate(name.c_str(), "local", 0);
    MdnsEntrySetHost(entry, "peer.local");
    MdnsEntrySetPort(entry, 4711);

    std::string txt;
    const std::string items[] = {"txtvers=1", "id=peer", "path=/ship/", "ski=" + ski, "register=false"};
    for (const std::string& item : items) {
      txt += static_cast<char>(item.size());
      txt += item;
    }

    EXPECT_EQ(MdnsEntryParseTxtRecord(entry, txt.data(), static_cast<uint16_t>(txt.size())), kEebusErrorOk);
    return entry;
  }

  ShipMdnsObject* mdns_{nullptr};
};

TEST_F(ShipMdnsTest, AddsAValidEntryOnceAndUpdatesItWhenItIsFoundAgain) {
  EXPECT_EQ(ShipMdnsAddEntry(Mdns(), MakeEntry("Peer", "1111")), kShipMdnsAddResultAdded);
  EXPECT_EQ(ShipMdnsAddEntry(Mdns(), MakeEntry("Peer", "1111")), kShipMdnsAddResultUpdated);
}

TEST_F(ShipMdnsTest, ResetEntriesDropsTheEntriesAndTheirSlotsSoTheListDoesNotGrowWithEveryCycle) {
  // One browse cycle: the list is reset, then the peers that were found are added
  const auto cycle = [this] {
    ShipMdnsResetEntries(Mdns());
    EXPECT_EQ(ShipMdnsAddEntry(Mdns(), MakeEntry("Peer", "1111")), kShipMdnsAddResultAdded);
  };

  cycle();
  const size_t heap_after_one_cycle = heap_used;

  for (int i = 0; i < 50; i++) {
    cycle();
  }

  // The slots of the dropped entries are not kept: the same peer takes the same memory in every cycle
  EXPECT_EQ(heap_used, heap_after_one_cycle);

  ShipMdnsResetEntries(Mdns());
}

// What the callback of the pairing browse was given
struct FoundPairingEntries {
  int calls{0};
  std::vector<std::string> names;
  void* ctx{nullptr};
};

FoundPairingEntries found_pairing;

// The receiver of the entries owns them
void OnPairingEntriesFound(Vector* found, void* ctx) {
  found_pairing.calls++;
  found_pairing.ctx = ctx;
  for (size_t i = 0; i < VectorGetSize(found); i++) {
    const ShipPairingEntry* const entry = static_cast<const ShipPairingEntry*>(VectorGetElement(found, i));
    found_pairing.names.emplace_back(ShipPairingEntryGetName(entry));
  }

  VectorFreeElements(found);
  VectorDestruct(found);
  EEBUS_FREE(found);
}

using TxtPairs = std::vector<std::pair<std::string, std::string>>;

// The TXT record of the requests of the tests, in the order of the specification
TxtPairs PairingTxtPairs() {
  return {
      {   "txtvers",          "1"},
      {   "parType",   "fpSha256"},
      {     "forId",        "for"},
      {    "forPar",         "AA"},
      {   "trustId",      "trust"},
      {  "trustPar",         "BB"},
      {"trustCurve",      "P-256"},
      {      "type",      "addCu"},
      {"trustNonce",         "CC"},
      {       "alg", "hmacSha256"},
      {    "digest",         "DD"},
  };
}

// The TXT record of a request in the wire format. A key in `without` is left out
std::string PairingTxt(const std::string& without = "") {
  std::string txt;
  for (const auto& [key, value] : PairingTxtPairs()) {
    if (key == without) {
      continue;
    }

    const std::string item = key + "=" + value;
    txt += static_cast<char>(item.size());
    txt += item;
  }

  return txt;
}

TxtPairs TxtOf(const ShipMdnsPairingService* service) {
  TxtPairs pairs;
  for (const ShipMdnsTxtItem* item = service->txt; item->key != nullptr; item++) {
    pairs.emplace_back(item->key, item->value);
  }

  return pairs;
}

// The platform part is given the instance, the unused port, the TTL and the TXT record in the order of the
// specification
Matcher<const ShipMdnsPairingService*> IsPairingService(const std::string& instance_name, const TxtPairs& txt) {
  return AllOf(
      Pointee(Field(&ShipMdnsPairingService::instance_name, StrEq(instance_name))),
      Pointee(Field(&ShipMdnsPairingService::port, Eq(static_cast<uint16_t>(SHIP_PAIRING_UNUSED_PORT)))),
      Pointee(Field(&ShipMdnsPairingService::ttl_seconds, Eq(static_cast<uint32_t>(SHIP_PAIRING_DNS_TTL_SECONDS)))),
      ResultOf(TxtOf, Eq(txt))
  );
}

class ShipMdnsPairingTest : public ShipMdnsTest {
 protected:
  void SetUp() override {
    found_pairing = FoundPairingEntries();
    ShipMdnsTest::SetUp();
  }

  static ShipPairingEntry* MakeRequest(const std::string& name, const std::string& without = "") {
    ShipPairingEntry* const entry = ShipPairingEntryCreate(name.c_str(), SHIP_PAIRING_DOMAIN, 0);

    const std::string txt = PairingTxt(without);
    EXPECT_EQ(ShipPairingEntryParseTxtRecord(entry, txt.data(), static_cast<uint16_t>(txt.size())), kEebusErrorOk);
    return entry;
  }

  ShipMdnsImplObject* Impl() const {
    return SHIP_MDNS_IMPL_OBJECT(mdns_impl_mock);
  }

  EebusError StartBrowse(void* ctx = nullptr) {
    EXPECT_CALL(*mdns_impl_mock->gmock, StartPairingBrowse(Impl())).WillOnce(Return(kEebusErrorOk));
    return SHIP_MDNS_START_PAIRING_BROWSE(mdns_, OnPairingEntriesFound, ctx);
  }

  ShipMdnsAddResult AddFound(const std::string& name, const std::string& txt) {
    return ShipMdnsAddPairingEntry(Mdns(), name.c_str(), txt.data(), static_cast<uint16_t>(txt.size()));
  }
};

TEST_F(ShipMdnsPairingTest, ReportsPairingSupport) {
  EXPECT_TRUE(SHIP_MDNS_SUPPORTS_PAIRING(mdns_));
}

TEST_F(ShipMdnsPairingTest, TheBrowseIsOnBetweenStartAndStop) {
  EXPECT_FALSE(ShipMdnsIsPairingBrowseOn(Mdns()));

  EXPECT_EQ(StartBrowse(), kEebusErrorOk);
  EXPECT_TRUE(ShipMdnsIsPairingBrowseOn(Mdns()));

  // Once here and once when the fixture deletes ShipMdns, which stops it
  EXPECT_CALL(*mdns_impl_mock->gmock, StopPairingBrowse(Impl())).Times(2);
  SHIP_MDNS_STOP_PAIRING_BROWSE(mdns_);
  EXPECT_FALSE(ShipMdnsIsPairingBrowseOn(Mdns()));
}

TEST_F(ShipMdnsPairingTest, TheBrowseNeedsACallback) {
  EXPECT_CALL(*mdns_impl_mock->gmock, StartPairingBrowse(_)).Times(0);

  EXPECT_EQ(SHIP_MDNS_START_PAIRING_BROWSE(mdns_, nullptr, nullptr), kEebusErrorInputArgumentNull);
  EXPECT_FALSE(ShipMdnsIsPairingBrowseOn(Mdns()));
}

TEST_F(ShipMdnsPairingTest, TheBrowseIsNotOnWhenThePlatformCannotStartIt) {
  EXPECT_CALL(*mdns_impl_mock->gmock, StartPairingBrowse(Impl())).WillOnce(Return(kEebusErrorInit));

  EXPECT_EQ(SHIP_MDNS_START_PAIRING_BROWSE(mdns_, OnPairingEntriesFound, nullptr), kEebusErrorInit);
  EXPECT_FALSE(ShipMdnsIsPairingBrowseOn(Mdns()));
}

TEST_F(ShipMdnsPairingTest, GivesTheFoundRequestsToTheCallbackOfTheBrowse) {
  int context = 0;
  EXPECT_EQ(StartBrowse(&context), kEebusErrorOk);

  EXPECT_EQ(AddFound("Request A", PairingTxt()), kShipMdnsAddResultAdded);
  EXPECT_EQ(AddFound("Request B", PairingTxt()), kShipMdnsAddResultAdded);
  ShipMdnsNotifyPairingEntries(Mdns());

  EXPECT_EQ(found_pairing.calls, 1);
  EXPECT_EQ(found_pairing.ctx, &context);
  EXPECT_EQ(found_pairing.names, (std::vector<std::string>{"Request A", "Request B"}));

  ShipMdnsResetPairingEntries(Mdns());
}

TEST_F(ShipMdnsPairingTest, ARequestFoundAgainReplacesTheKnownOne) {
  EXPECT_EQ(StartBrowse(), kEebusErrorOk);

  EXPECT_EQ(AddFound("Request", PairingTxt()), kShipMdnsAddResultAdded);
  EXPECT_EQ(AddFound("Request", PairingTxt()), kShipMdnsAddResultUpdated);
  ShipMdnsNotifyPairingEntries(Mdns());

  EXPECT_EQ(found_pairing.names, (std::vector<std::string>{"Request"}));

  ShipMdnsResetPairingEntries(Mdns());
}

TEST_F(ShipMdnsPairingTest, ADamagedTxtRecordIsDroppedAndNothingIsReported) {
  EXPECT_EQ(StartBrowse(), kEebusErrorOk);

  // The length byte of the item is larger than what is left
  EXPECT_EQ(AddFound("Request", std::string("\x40txtvers=1")), kShipMdnsAddResultDropped);
  ShipMdnsNotifyPairingEntries(Mdns());

  EXPECT_EQ(found_pairing.calls, 0);
}

TEST_F(ShipMdnsPairingTest, ResettingTheRequestsDropsThem) {
  EXPECT_EQ(StartBrowse(), kEebusErrorOk);

  EXPECT_EQ(AddFound("Request", PairingTxt()), kShipMdnsAddResultAdded);
  ShipMdnsResetPairingEntries(Mdns());
  ShipMdnsNotifyPairingEntries(Mdns());

  EXPECT_EQ(found_pairing.calls, 0);
}

TEST_F(ShipMdnsPairingTest, NothingIsReportedWithoutABrowse) {
  EXPECT_EQ(AddFound("Request", PairingTxt()), kShipMdnsAddResultAdded);
  ShipMdnsNotifyPairingEntries(Mdns());

  EXPECT_EQ(found_pairing.calls, 0);

  ShipMdnsResetPairingEntries(Mdns());
}

TEST_F(ShipMdnsPairingTest, NothingIsReportedAfterTheBrowseWasStopped) {
  EXPECT_EQ(StartBrowse(), kEebusErrorOk);
  EXPECT_EQ(AddFound("Request", PairingTxt()), kShipMdnsAddResultAdded);

  // Once here and once when the fixture deletes ShipMdns, which stops it
  EXPECT_CALL(*mdns_impl_mock->gmock, StopPairingBrowse(Impl())).Times(2);
  SHIP_MDNS_STOP_PAIRING_BROWSE(mdns_);
  ShipMdnsNotifyPairingEntries(Mdns());

  EXPECT_EQ(found_pairing.calls, 0);

  ShipMdnsResetPairingEntries(Mdns());
}

TEST_F(ShipMdnsPairingTest, GivesThePlatformTheRequestToAnnounce) {
  ShipPairingEntry* const request = MakeRequest("Request");

  EXPECT_CALL(*mdns_impl_mock->gmock, RegisterPairingService(Impl(), IsPairingService("Request", PairingTxtPairs())))
      .WillOnce(Return(kEebusErrorOk));
  EXPECT_CALL(*mdns_impl_mock->gmock, DeregisterPairingService(Impl()));

  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, request), kEebusErrorOk);

  // The announcement does not depend on the entry of the caller
  ShipPairingEntryDelete(request);
}

TEST_F(ShipMdnsPairingTest, ACorrectedRequestReplacesTheAnnouncedOneAfterItWasWithdrawn) {
  ShipPairingEntry* const first  = MakeRequest("First");
  ShipPairingEntry* const second = MakeRequest("Second");

  {
    InSequence sequence;
    EXPECT_CALL(*mdns_impl_mock->gmock, RegisterPairingService(Impl(), IsPairingService("First", PairingTxtPairs())))
        .WillOnce(Return(kEebusErrorOk));
    EXPECT_CALL(*mdns_impl_mock->gmock, DeregisterPairingService(Impl()));
    EXPECT_CALL(*mdns_impl_mock->gmock, RegisterPairingService(Impl(), IsPairingService("Second", PairingTxtPairs())))
        .WillOnce(Return(kEebusErrorOk));
    EXPECT_CALL(*mdns_impl_mock->gmock, DeregisterPairingService(Impl()));
  }

  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, first), kEebusErrorOk);
  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, second), kEebusErrorOk);

  ShipPairingEntryDelete(first);
  ShipPairingEntryDelete(second);
}

TEST_F(ShipMdnsPairingTest, ARequestWithoutAKeyIsNotAnnouncedAndTheAnnouncedOneStays) {
  ShipPairingEntry* const good       = MakeRequest("Good");
  ShipPairingEntry* const incomplete = MakeRequest("Incomplete", "digest");

  // Only the good request is announced, and it is still announced when ShipMdns stops
  EXPECT_CALL(*mdns_impl_mock->gmock, RegisterPairingService(Impl(), _)).WillOnce(Return(kEebusErrorOk));
  EXPECT_CALL(*mdns_impl_mock->gmock, DeregisterPairingService(Impl())).Times(1);

  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, good), kEebusErrorOk);
  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, incomplete), kEebusErrorInput);

  ShipPairingEntryDelete(good);
  ShipPairingEntryDelete(incomplete);
}

TEST_F(ShipMdnsPairingTest, ThereIsNothingToAnnounceWithoutARequest) {
  EXPECT_CALL(*mdns_impl_mock->gmock, RegisterPairingService(_, _)).Times(0);

  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, nullptr), kEebusErrorInputArgumentNull);
}

TEST_F(ShipMdnsPairingTest, NothingIsAnnouncedWhenThePlatformFailsAndNothingIsWithdrawnLater) {
  ShipPairingEntry* const request = MakeRequest("Request");

  EXPECT_CALL(*mdns_impl_mock->gmock, RegisterPairingService(Impl(), _)).WillOnce(Return(kEebusErrorInit));
  EXPECT_CALL(*mdns_impl_mock->gmock, DeregisterPairingService(_)).Times(0);

  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, request), kEebusErrorInit);
  SHIP_MDNS_DEREGISTER_PAIRING_SERVICE(mdns_);

  ShipPairingEntryDelete(request);
}

TEST_F(ShipMdnsPairingTest, WithdrawsTheAnnouncedRequestOnce) {
  ShipPairingEntry* const request = MakeRequest("Request");

  EXPECT_CALL(*mdns_impl_mock->gmock, RegisterPairingService(Impl(), _)).WillOnce(Return(kEebusErrorOk));
  EXPECT_CALL(*mdns_impl_mock->gmock, DeregisterPairingService(Impl())).Times(1);

  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, request), kEebusErrorOk);
  SHIP_MDNS_DEREGISTER_PAIRING_SERVICE(mdns_);
  SHIP_MDNS_DEREGISTER_PAIRING_SERVICE(mdns_);

  ShipPairingEntryDelete(request);
}

// The request goes with the service: deleting ShipMdns (which stops it) withdraws it. The expectation is met when the
// fixture deletes ShipMdns
TEST_F(ShipMdnsPairingTest, StoppingWithdrawsTheAnnouncedRequest) {
  ShipPairingEntry* const request = MakeRequest("Request");

  EXPECT_CALL(*mdns_impl_mock->gmock, RegisterPairingService(Impl(), _)).WillOnce(Return(kEebusErrorOk));
  EXPECT_CALL(*mdns_impl_mock->gmock, DeregisterPairingService(Impl())).Times(1);
  EXPECT_CALL(*mdns_impl_mock->gmock, StopPairingBrowse(Impl())).Times(1);

  EXPECT_EQ(SHIP_MDNS_REGISTER_PAIRING_SERVICE(mdns_, request), kEebusErrorOk);
  ShipPairingEntryDelete(request);
}

}  // namespace
