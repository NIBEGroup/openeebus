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
#include "src/ship/mdns/mdns_dns/mdns_dns_service_container.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include "tests/unit_tests/memory_leak.inc"
#include "tests/unit_tests/ship/mdns/mdns_dns/mdns_dns_packet.h"

using namespace mdns_dns_test;

namespace {

class MdnsDnsServiceContainerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    MdnsDnsServiceContainerConstruct(&container_, kBound);
  }

  void TearDown() override {
    MdnsDnsServiceContainerDestruct(&container_);

    // Every service was given back
    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }

  EebusError Add(const std::string& name) {
    return MdnsDnsServiceContainerAdd(&container_, {Raw(name), name.size()});
  }

  MdnsDnsService* Find(const std::string& name) const {
    return MdnsDnsServiceContainerFind(&container_, {Raw(name), name.size()});
  }

  size_t Size() const {
    return MdnsDnsServiceContainerGetSize(&container_);
  }

  static constexpr size_t kBound = 3;
  MdnsDnsServiceContainer container_;
};

// A container with the bound of the browse thread, that is filled from packets
class MdnsDnsServiceContainerParseTest : public ::testing::Test {
 protected:
  void SetUp() override {
    MdnsDnsServiceContainerConstruct(&container_, MDNS_DNS_MAX_SERVICES);
  }

  void TearDown() override {
    MdnsDnsServiceContainerDestruct(&container_);

    // The services of every browse cycle were given back
    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }

  void Parse(const Bytes& msg) {
    MdnsDnsServiceContainerParseResponse(&container_, msg.data(), msg.size());
  }

  size_t Count() const {
    return MdnsDnsServiceContainerGetSize(&container_);
  }

  MdnsDnsService& S(size_t i) const {
    return *MdnsDnsServiceContainerGet(&container_, i);
  }

  MdnsDnsServiceContainer container_;
};

// A container for the shippairing instances: only their TXT record is wanted
class MdnsDnsServiceContainerPairingTest : public MdnsDnsServiceContainerParseTest {
 protected:
  void SetUp() override {
    MdnsDnsServiceContainerConstructForService(&container_, MDNS_DNS_MAX_SERVICES, "_shippairing._tcp.local", true);
  }

  static Bytes PairingPtrRdata(const std::string& instance) {
    Bytes r;
    PutName(r, instance + "._shippairing._tcp.local");
    return r;
  }
};

// A name that is spelled out in a packet of its own
Bytes NameBytes(const std::string& name) {
  Bytes b;
  PutName(b, name);
  return b;
}

}  // namespace

TEST_F(MdnsDnsServiceContainerTest, KeepsTheServicesInTheOrderTheyWereAdded) {
  EXPECT_EQ(Add("One"), kEebusErrorOk);
  EXPECT_EQ(Add("Two"), kEebusErrorOk);

  ASSERT_EQ(Size(), 2u);
  EXPECT_STREQ(MdnsDnsServiceContainerGet(&container_, 0)->instance_name, "One");
  EXPECT_STREQ(MdnsDnsServiceContainerGet(&container_, 1)->instance_name, "Two");
}

TEST_F(MdnsDnsServiceContainerTest, FindMatchesTheWholeInstanceName) {
  Add("Demo");
  Add("Demo (2)");

  ASSERT_NE(Find("Demo"), nullptr);
  EXPECT_STREQ(Find("Demo")->instance_name, "Demo");
  ASSERT_NE(Find("Demo (2)"), nullptr);
  EXPECT_STREQ(Find("Demo (2)")->instance_name, "Demo (2)");

  // A prefix of a tracked name, and a name that is not tracked
  EXPECT_EQ(Find("Dem"), nullptr);
  EXPECT_EQ(Find("Demo (3)"), nullptr);
}

TEST_F(MdnsDnsServiceContainerTest, AddStopsAtTheBound) {
  for (size_t i = 0; i < kBound; i++) {
    EXPECT_EQ(Add("Inst" + std::to_string(i)), kEebusErrorOk);
  }

  EXPECT_EQ(Add("OneTooMany"), kEebusErrorMemory);
  EXPECT_EQ(Size(), kBound);
  EXPECT_EQ(Find("OneTooMany"), nullptr);
}

TEST_F(MdnsDnsServiceContainerTest, AddRejectsAnInvalidInstanceName) {
  EXPECT_EQ(Add(""), kEebusErrorInputArgument);
  EXPECT_EQ(Add(std::string(MDNS_DNS_INSTANCE_NAME_SIZE, 'n')), kEebusErrorInputArgument);
  EXPECT_EQ(MdnsDnsServiceContainerAdd(&container_, {nullptr, 3}), kEebusErrorInputArgument);
  EXPECT_EQ(Size(), 0u);
}

TEST_F(MdnsDnsServiceContainerTest, ClearStartsTheNextCycleFromNothing) {
  Add("Demo");
  const size_t heap_with_one_cycle = heap_used;

  // Many cycles in a row: nothing stays behind and the container does not grow
  for (int cycle = 0; cycle < 20; cycle++) {
    MdnsDnsServiceContainerClear(&container_);
    EXPECT_EQ(Size(), 0u);
    EXPECT_EQ(Find("Demo"), nullptr);

    EXPECT_EQ(Add("Demo"), kEebusErrorOk);
    ASSERT_EQ(Size(), 1u);
  }

  EXPECT_EQ(heap_used, heap_with_one_cycle);
}

TEST_F(MdnsDnsServiceContainerTest, IsCompleteNeedsAtLeastOneServiceWithEverything) {
  EXPECT_FALSE(MdnsDnsServiceContainerIsComplete(&container_));

  Add("One");
  Add("Two");
  EXPECT_FALSE(MdnsDnsServiceContainerIsComplete(&container_));

  MdnsDnsService* const one = Find("One");
  one->has_srv = one->has_txt = one->has_ip = true;
  EXPECT_FALSE(MdnsDnsServiceContainerIsComplete(&container_));

  MdnsDnsService* const two = Find("Two");
  two->has_srv = two->has_txt = two->has_ip = true;
  EXPECT_TRUE(MdnsDnsServiceContainerIsComplete(&container_));
}

TEST_F(MdnsDnsServiceContainerParseTest, ParsesAllRecordsOfOneInstance) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(4712, "myhost.local"));
  PutRecord(rr, "Demo._ship._tcp.local", 16, TxtRdata("ski=abc"));
  PutRecord(rr, "myhost.local", 1, {192, 168, 0, 7});
  Parse(Response(1, 3, rr));

  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).instance_name, "Demo");
  EXPECT_STREQ(S(0).host, "myhost.local");
  EXPECT_EQ(S(0).port, 4712);
  EXPECT_TRUE(S(0).has_srv);
  EXPECT_TRUE(S(0).has_txt);
  EXPECT_EQ(S(0).txt_len, 8);
  EXPECT_TRUE(S(0).has_ip);
  EXPECT_EQ(Bytes(S(0).ip, S(0).ip + 4), (Bytes{192, 168, 0, 7}));
  EXPECT_TRUE(MdnsDnsServiceContainerIsComplete(&container_));
}

TEST_F(MdnsDnsServiceContainerParseTest, MergesRecordsThatArriveInSeparatePackets) {
  Bytes ptr;
  PutRecord(ptr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  Parse(Response(1, 0, ptr));
  ASSERT_EQ(Count(), 1u);
  EXPECT_FALSE(S(0).has_srv);
  EXPECT_FALSE(MdnsDnsServiceContainerIsComplete(&container_));

  Bytes srv;
  PutRecord(srv, "Demo._ship._tcp.local", 33, SrvRdata(4712, "myhost.local"));
  PutRecord(srv, "Demo._ship._tcp.local", 16, TxtRdata("ski=abc"));
  Parse(Response(0, 2, srv));
  EXPECT_EQ(Count(), 1u);
  EXPECT_TRUE(S(0).has_srv);
  EXPECT_TRUE(S(0).has_txt);
  EXPECT_FALSE(MdnsDnsServiceContainerIsComplete(&container_));

  Bytes a;
  PutRecord(a, "myhost.local", 1, {10, 0, 0, 1});
  Parse(Response(0, 1, a));
  EXPECT_TRUE(MdnsDnsServiceContainerIsComplete(&container_));
}

TEST_F(MdnsDnsServiceContainerParseTest, KeepsInstancesWhoseNamesShareAPrefixApart) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo (2)"));
  PutRecord(rr, "Demo (2)._ship._tcp.local", 33, SrvRdata(2, "second.local"));
  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(1, "first.local"));
  Parse(Response(2, 2, rr));

  ASSERT_EQ(Count(), 2u);
  EXPECT_STREQ(S(0).host, "first.local");
  EXPECT_EQ(S(0).port, 1);
  EXPECT_STREQ(S(1).host, "second.local");
  EXPECT_EQ(S(1).port, 2);
}

TEST_F(MdnsDnsServiceContainerParseTest, AddressGoesToEveryServiceOnTheHost) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("One"));
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Two"));
  PutRecord(rr, "One._ship._tcp.local", 33, SrvRdata(1, "myhost.local"));
  PutRecord(rr, "Two._ship._tcp.local", 33, SrvRdata(2, "myhost.local"));
  PutRecord(rr, "myhost.local", 1, {10, 0, 0, 9});
  Parse(Response(2, 3, rr));

  ASSERT_EQ(Count(), 2u);
  EXPECT_TRUE(S(0).has_ip);
  EXPECT_TRUE(S(1).has_ip);
}

TEST_F(MdnsDnsServiceContainerParseTest, IgnoresTheRecordsOfOtherServiceTypes) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));

  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(4712, "myhost.local"));
  PutRecord(rr, "Demo._ship._tcp.local", 16, TxtRdata("ski=abc"));

  // A printer that has the name of the SHIP instance, and comes last: its SRV and TXT must not change the SHIP service
  PutRecord(rr, "Demo._printer._tcp.local", 33, SrvRdata(631, "printer.local"));
  PutRecord(rr, "Demo._printer._tcp.local", 16, TxtRdata("rp=ipp/print"));
  Parse(Response(1, 4, rr));

  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).host, "myhost.local");
  EXPECT_EQ(S(0).port, 4712);
  EXPECT_EQ(S(0).txt_len, 8);
}

TEST_F(MdnsDnsServiceContainerParseTest, MatchesTheServiceNameAndTheInstanceIgnoringTheCase) {
  Bytes rr;
  PutRecord(rr, "_SHIP._TCP.local", 12, NameBytes("Demo._SHIP._TCP.local"));
  PutRecord(rr, "DEMO._ship._tcp.LOCAL", 33, SrvRdata(4712, "MyHost.local"));
  PutRecord(rr, "demo._Ship._Tcp.local", 16, TxtRdata("ski=abc"));
  Parse(Response(1, 2, rr));

  // One service, with the instance name as the PTR gave it and the host as the SRV gave it
  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).instance_name, "Demo");
  EXPECT_STREQ(S(0).host, "MyHost.local");
  EXPECT_EQ(S(0).port, 4712);
  EXPECT_EQ(S(0).txt_len, 8);
}

TEST_F(MdnsDnsServiceContainerParseTest, DoesNotTrackTheInstancesOfOtherServiceTypes) {
  Bytes rr;
  // The PTR of another service type with an instance of its own, and a SHIP PTR whose target is of another type
  PutRecord(rr, "_printer._tcp.local", 12, NameBytes("Demo._printer._tcp.local"));
  PutRecord(rr, "_ship._tcp.local", 12, NameBytes("One._printer._tcp.local"));
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Two"));
  Parse(Response(1, 3, rr));

  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).instance_name, "Two");
}

TEST_F(MdnsDnsServiceContainerParseTest, IgnoresAQueryAndAMalformedPacket) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));

  Parse(Response(1, 0, rr, 0x0000));  // not a response
  EXPECT_EQ(Count(), 0u);

  Bytes truncated = Response(1, 0, rr);
  truncated.resize(truncated.size() - 6);
  Parse(truncated);
  EXPECT_EQ(Count(), 0u);

  Parse(Bytes{0, 0, 0x84});  // shorter than the header
  EXPECT_EQ(Count(), 0u);
}

TEST_F(MdnsDnsServiceContainerParseTest, StopsAtTheBoundOfTheContainer) {
  Bytes rr;
  for (int i = 0; i < 3; i++) {
    PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Inst" + std::to_string(i)));
  }

  MdnsDnsServiceContainer small;
  MdnsDnsServiceContainerConstruct(&small, 2);

  const Bytes msg = Response(3, 0, rr);
  MdnsDnsServiceContainerParseResponse(&small, msg.data(), msg.size());
  EXPECT_EQ(MdnsDnsServiceContainerGetSize(&small), 2u);

  MdnsDnsServiceContainerDestruct(&small);
}

TEST_F(MdnsDnsServiceContainerParseTest, TracksManyInstancesUpToTheBound) {
  const int instances = static_cast<int>(MDNS_DNS_MAX_SERVICES) + 10;

  Bytes rr;
  for (int i = 0; i < instances; i++) {
    PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Inst" + std::to_string(i)));
  }

  Parse(Response(static_cast<uint16_t>(instances), 0, rr));

  // More than the old fixed array of 32 are tracked, the bound only keeps a flood from using up the heap
  EXPECT_EQ(Count(), static_cast<size_t>(MDNS_DNS_MAX_SERVICES));
  EXPECT_STREQ(S(0).instance_name, "Inst0");
  EXPECT_STREQ(
      S(MDNS_DNS_MAX_SERVICES - 1).instance_name,
      ("Inst" + std::to_string(MDNS_DNS_MAX_SERVICES - 1)).c_str()
  );
}

TEST_F(MdnsDnsServiceContainerParseTest, FollowsCompressionPointersInEveryName) {
  Bytes msg;
  PutU16(msg, 0);
  PutU16(msg, 0x8400);
  PutU16(msg, 0);
  PutU16(msg, 1);
  PutU16(msg, 0);
  PutU16(msg, 3);

  const auto put_record_header = [&msg](uint16_t type) {
    PutU16(msg, type);
    PutU16(msg, 0x8001);
    msg.insert(msg.end(), {0, 0, 0x11, 0x94});  // TTL
  };

  // PTR: the name "_ship._tcp.local" is right after the header, the target is "Demo" + a pointer to it
  const uint16_t service_type_pos = static_cast<uint16_t>(msg.size());
  PutName(msg, "_ship._tcp.local");
  put_record_header(12);
  Bytes ptr_rdata;
  PutLabel(ptr_rdata, "Demo");
  PutPointer(ptr_rdata, service_type_pos);
  PutU16(msg, static_cast<uint16_t>(ptr_rdata.size()));
  const uint16_t instance_pos = static_cast<uint16_t>(msg.size());
  msg.insert(msg.end(), ptr_rdata.begin(), ptr_rdata.end());

  // SRV: named by a pointer to the PTR target, the host is spelled out in the rdata after priority, weight and port
  PutPointer(msg, instance_pos);
  put_record_header(33);
  Bytes srv_rdata;
  PutU16(srv_rdata, 0);
  PutU16(srv_rdata, 0);
  PutU16(srv_rdata, 4712);
  PutName(srv_rdata, "myhost.local");
  PutU16(msg, static_cast<uint16_t>(srv_rdata.size()));
  const uint16_t host_pos = static_cast<uint16_t>(msg.size() + 6);
  msg.insert(msg.end(), srv_rdata.begin(), srv_rdata.end());

  // TXT: named by the same pointer
  PutPointer(msg, instance_pos);
  put_record_header(16);
  const Bytes txt = TxtRdata("ski=abc");
  PutU16(msg, static_cast<uint16_t>(txt.size()));
  msg.insert(msg.end(), txt.begin(), txt.end());

  // A: named by a pointer to the host name inside the SRV rdata
  PutPointer(msg, host_pos);
  put_record_header(1);
  PutU16(msg, 4);
  msg.insert(msg.end(), {10, 1, 2, 3});

  Parse(msg);

  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).instance_name, "Demo");
  EXPECT_STREQ(S(0).host, "myhost.local");
  EXPECT_EQ(S(0).port, 4712);
  EXPECT_TRUE(S(0).has_txt);
  EXPECT_TRUE(S(0).has_ip);
  EXPECT_EQ(Bytes(S(0).ip, S(0).ip + 4), (Bytes{10, 1, 2, 3}));
}

TEST_F(MdnsDnsServiceContainerParseTest, KeepsTheDotsOfAnInstanceName) {
  Bytes rr;
  PutName(rr, "_ship._tcp.local");
  PutU16(rr, 12);
  PutU16(rr, 0x8001);
  rr.insert(rr.end(), {0, 0, 0x11, 0x94});
  Bytes rdata;
  PutLabel(rdata, "Heat pump v1.2");
  PutName(rdata, "_ship._tcp.local");
  PutU16(rr, static_cast<uint16_t>(rdata.size()));
  rr.insert(rr.end(), rdata.begin(), rdata.end());

  Parse(Response(1, 0, rr));

  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).instance_name, "Heat pump v1.2");
}

TEST_F(MdnsDnsServiceContainerParseTest, KeepsALongHostWhole) {
  // Three labels of 60 bytes: 182 characters, far more than a typical host
  const std::string label(60, 'h');
  const std::string host = label + "." + label + "." + label;

  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(1, host));
  Parse(Response(1, 1, rr));

  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).host, host.c_str());
}

TEST_F(MdnsDnsServiceContainerParseTest, DropsAHostThatIsTooLongAndKeepsTheStoredOne) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(1, "myhost.local"));
  Parse(Response(1, 1, rr));
  ASSERT_EQ(Count(), 1u);
  ASSERT_STREQ(S(0).host, "myhost.local");

  // Five labels of 60 bytes: longer than a name can be
  const std::string label(60, 'h');
  const Bytes rdata = SrvRdata(2, label + "." + label + "." + label + "." + label + "." + label);
  Bytes srv;
  PutRecord(srv, "Demo._ship._tcp.local", 33, rdata);
  Parse(Response(0, 1, srv));

  EXPECT_STREQ(S(0).host, "myhost.local");
  EXPECT_EQ(S(0).port, 1);
}

TEST_F(MdnsDnsServiceContainerParseTest, ASecondRoundOfRecordsReplacesHostAndTxtWithoutLeaking) {
  Bytes first;
  PutRecord(first, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(first, "Demo._ship._tcp.local", 33, SrvRdata(1, "myhost.local"));
  PutRecord(first, "Demo._ship._tcp.local", 16, TxtRdata("ski=abc"));
  Parse(Response(1, 2, first));
  const size_t heap_after_first = heap_used;

  // The same instance again with the same sizes, then with other sizes
  Parse(Response(1, 2, first));
  EXPECT_EQ(heap_used, heap_after_first);

  Bytes second;
  PutRecord(second, "Demo._ship._tcp.local", 33, SrvRdata(2, "another-host.local"));
  PutRecord(second, "Demo._ship._tcp.local", 16, TxtRdata("ski=abcdef"));
  Parse(Response(0, 2, second));

  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).host, "another-host.local");
  EXPECT_EQ(S(0).port, 2);
  EXPECT_EQ(S(0).txt_len, 11u);
}

TEST_F(MdnsDnsServiceContainerParseTest, RepeatedRecordsAreNewsOnlyTheFirstTime) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(4712, "myhost.local"));
  PutRecord(rr, "Demo._ship._tcp.local", 16, TxtRdata("ski=abc"));

  Parse(Response(1, 2, rr));
  ASSERT_EQ(Count(), 1u);
  EXPECT_TRUE(MdnsDnsServiceTakeUpdate(&S(0)));

  // The same packet again, e.g. the reply to another browser: nothing to report and nothing allocated
  const size_t heap_with_the_service = heap_used;
  Parse(Response(1, 2, rr));
  EXPECT_FALSE(MdnsDnsServiceTakeUpdate(&S(0)));
  EXPECT_EQ(heap_used, heap_with_the_service);

  // The address of the host arrives later
  Bytes a;
  PutRecord(a, "myhost.local", 1, {10, 0, 0, 1});
  Parse(Response(0, 1, a));
  EXPECT_TRUE(MdnsDnsServiceTakeUpdate(&S(0)));
  EXPECT_FALSE(MdnsDnsServiceTakeUpdate(&S(0)));
}

TEST_F(MdnsDnsServiceContainerParseTest, IgnoresARecordWithABrokenName) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(1, "myhost.local"));
  PutRecord(rr, "myhost.local", 1, {10, 0, 0, 9});
  Parse(Response(1, 2, rr));
  ASSERT_TRUE(S(0).has_ip);

  // A name that points to itself: nothing matches, nothing hangs
  Bytes loop;
  const uint16_t pos = static_cast<uint16_t>(12);
  PutPointer(loop, pos);
  PutU16(loop, 1);
  PutU16(loop, 0x8001);
  loop.insert(loop.end(), {0, 0, 0x11, 0x94});
  PutU16(loop, 4);
  loop.insert(loop.end(), {1, 2, 3, 4});
  Parse(Response(0, 1, loop));

  EXPECT_EQ(Bytes(S(0).ip, S(0).ip + 4), (Bytes{10, 0, 0, 9}));
}

TEST_F(MdnsDnsServiceContainerPairingTest, TracksTheInstancesOfThePairingService) {
  Bytes rr;
  PutRecord(rr, "_shippairing._tcp.local", 12, PairingPtrRdata("Control Unit #1"));
  PutRecord(rr, "Control Unit #1._shippairing._tcp.local", 16, TxtRdata("txtvers=1"));
  Parse(Response(1, 1, rr));

  ASSERT_EQ(Count(), 1u);
  EXPECT_STREQ(S(0).instance_name, "Control Unit #1");
  EXPECT_TRUE(S(0).has_txt);
  EXPECT_EQ(S(0).txt_len, 10);
}

TEST_F(MdnsDnsServiceContainerPairingTest, IgnoresTheRecordsOfTheShipService) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(rr, "Demo._ship._tcp.local", 16, TxtRdata("ski=abc"));
  Parse(Response(1, 1, rr));

  EXPECT_EQ(Count(), 0u);
}

TEST_F(MdnsDnsServiceContainerPairingTest, ShipContainerIgnoresThePairingService) {
  MdnsDnsServiceContainer ship;
  MdnsDnsServiceContainerConstruct(&ship, MDNS_DNS_MAX_SERVICES);

  Bytes rr;
  PutRecord(rr, "_shippairing._tcp.local", 12, PairingPtrRdata("Control Unit #1"));
  const Bytes msg = Response(1, 0, rr);
  MdnsDnsServiceContainerParseResponse(&ship, msg.data(), msg.size());

  EXPECT_EQ(MdnsDnsServiceContainerGetSize(&ship), 0u);
  MdnsDnsServiceContainerDestruct(&ship);
}

TEST_F(MdnsDnsServiceContainerPairingTest, IsCompleteWithTheTxtRecordAlone) {
  Bytes rr;
  PutRecord(rr, "_shippairing._tcp.local", 12, PairingPtrRdata("One"));
  Parse(Response(1, 0, rr));

  // No SRV and no address: that is all a pairing request ever has to be read from
  EXPECT_FALSE(MdnsDnsServiceContainerIsComplete(&container_));

  Bytes txt;
  PutRecord(txt, "One._shippairing._tcp.local", 16, TxtRdata("txtvers=1"));
  Parse(Response(0, 1, txt));

  EXPECT_TRUE(MdnsDnsServiceContainerIsComplete(&container_));
  EXPECT_FALSE(S(0).has_srv);
  EXPECT_FALSE(S(0).has_ip);
}
