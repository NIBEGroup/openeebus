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
#include "src/ship/mdns/mdns_dns/mdns_dns_record_iterator.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "tests/unit_tests/ship/mdns/mdns_dns/mdns_dns_packet.h"

using namespace mdns_dns_test;

namespace {

std::string TextOf(const MdnsDnsName& name) {
  char text[256];
  return MdnsDnsNameToText(&name, text, sizeof(text), nullptr) ? std::string(text) : std::string("<malformed>");
}

// All the records the iterator reports for a packet
std::vector<MdnsDnsRecord> Records(const Bytes& msg) {
  std::vector<MdnsDnsRecord> records;

  MdnsDnsRecordIterator it;
  MdnsDnsRecordIteratorConstruct(&it, msg.data(), msg.size());
  for (; !MdnsDnsRecordIteratorIsDone(&it); MdnsDnsRecordIteratorNext(&it)) {
    records.push_back(*MdnsDnsRecordIteratorGet(&it));
  }

  return records;
}

std::vector<MdnsDnsRecordType> TypesOf(const std::vector<MdnsDnsRecord>& records) {
  std::vector<MdnsDnsRecordType> types;
  for (const MdnsDnsRecord& record : records) {
    types.push_back(record.type);
  }

  return types;
}

}  // namespace

TEST(MdnsDnsRecordIteratorTest, ReportsTheRecordsOfOneInstance) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));
  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(4712, "myhost.local"));
  PutRecord(rr, "Demo._ship._tcp.local", 16, TxtRdata("ski=abc"));
  PutRecord(rr, "myhost.local", 1, {192, 168, 0, 7});

  // The names of the records point into the packet, which has to outlive them
  const Bytes msg                    = Response(1, 3, rr);
  const std::vector<MdnsDnsRecord> r = Records(msg);

  ASSERT_EQ(
      TypesOf(r),
      (std::vector<MdnsDnsRecordType>{kMdnsDnsRecordPtr, kMdnsDnsRecordSrv, kMdnsDnsRecordTxt, kMdnsDnsRecordA})
  );

  EXPECT_EQ(TextOf(r[0].owner), "_ship._tcp.local");
  EXPECT_EQ(TextOf(r[0].target), "Demo._ship._tcp.local");

  EXPECT_EQ(TextOf(r[1].owner), "Demo._ship._tcp.local");
  EXPECT_EQ(TextOf(r[1].target), "myhost.local");
  EXPECT_EQ(r[1].port, 4712);

  EXPECT_EQ(TextOf(r[2].owner), "Demo._ship._tcp.local");
  EXPECT_EQ(Bytes(r[2].data, r[2].data + r[2].data_len), (Bytes{7, 's', 'k', 'i', '=', 'a', 'b', 'c'}));

  EXPECT_EQ(TextOf(r[3].owner), "myhost.local");
  EXPECT_EQ(Bytes(r[3].data, r[3].data + r[3].data_len), (Bytes{192, 168, 0, 7}));
}

TEST(MdnsDnsRecordIteratorTest, FollowsCompressionPointersInEveryName) {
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

  const std::vector<MdnsDnsRecord> r = Records(msg);

  ASSERT_EQ(
      TypesOf(r),
      (std::vector<MdnsDnsRecordType>{kMdnsDnsRecordPtr, kMdnsDnsRecordSrv, kMdnsDnsRecordTxt, kMdnsDnsRecordA})
  );
  EXPECT_EQ(TextOf(r[0].target), "Demo._ship._tcp.local");
  EXPECT_EQ(TextOf(r[1].owner), "Demo._ship._tcp.local");
  EXPECT_EQ(TextOf(r[1].target), "myhost.local");
  EXPECT_EQ(TextOf(r[2].owner), "Demo._ship._tcp.local");
  EXPECT_EQ(TextOf(r[3].owner), "myhost.local");
}

TEST(MdnsDnsRecordIteratorTest, SkipsOtherClassesTypesAndRecordsTooShortForTheirType) {
  Bytes rr;
  PutRecord(rr, "Demo._ship._tcp.local", 28, Bytes(16, 1));  // AAAA
  PutRecord(rr, "Demo._ship._tcp.local", 33, Bytes(6, 0));   // SRV without a target
  PutRecord(rr, "myhost.local", 1, {1, 2, 3});               // A with 3 bytes

  Bytes chaos;
  PutName(chaos, "_ship._tcp.local");
  PutU16(chaos, 12);
  PutU16(chaos, 3);  // CH
  chaos.insert(chaos.end(), {0, 0, 0x11, 0x94});
  const Bytes rdata = PtrRdata("Demo");
  PutU16(chaos, static_cast<uint16_t>(rdata.size()));
  chaos.insert(chaos.end(), rdata.begin(), rdata.end());
  rr.insert(rr.end(), chaos.begin(), chaos.end());

  EXPECT_TRUE(Records(Response(4, 0, rr)).empty());
}

// The header of a record up to the length of its data
static void PutRecordHeader(Bytes& b, const std::string& owner, uint16_t type, uint16_t data_len) {
  PutName(b, owner);
  PutU16(b, type);
  PutU16(b, 0x8001);
  b.insert(b.end(), {0, 0, 0x11, 0x94});
  PutU16(b, data_len);
}

TEST(MdnsDnsRecordIteratorTest, SkipsAPtrWhoseDataIsEmptyAndDoesNotTakeTheNextRecordForItsTarget) {
  Bytes rr;
  PutRecordHeader(rr, "_ship._tcp.local", 12, 0);
  PutRecord(rr, "Demo._ship._tcp.local", 33, SrvRdata(4712, "myhost.local"));

  // The owner of the SRV is a well formed name that follows the PTR in the packet, but it is not the PTR's target
  const Bytes msg = Response(2, 0, rr);

  const std::vector<MdnsDnsRecord> r = Records(msg);

  EXPECT_EQ(TypesOf(r), (std::vector<MdnsDnsRecordType>{kMdnsDnsRecordSrv}));
}

TEST(MdnsDnsRecordIteratorTest, SkipsAPtrWhoseTargetRunsIntoTheNextRecord) {
  // The data has the label "Demo" but not the end of the name, which only the owner of the next record supplies
  Bytes rr;
  PutRecordHeader(rr, "_ship._tcp.local", 12, 5);
  PutLabel(rr, "Demo");
  PutRecord(rr, "x._ship._tcp.local", 33, SrvRdata(4712, "myhost.local"));

  const Bytes msg = Response(2, 0, rr);

  const std::vector<MdnsDnsRecord> r = Records(msg);

  EXPECT_EQ(TypesOf(r), (std::vector<MdnsDnsRecordType>{kMdnsDnsRecordSrv}));
}

TEST(MdnsDnsRecordIteratorTest, SkipsAnSrvWhoseTargetRunsIntoTheNextRecord) {
  // The data has the port and the label "my" of the target, but not the end of the name
  Bytes rr;
  PutRecordHeader(rr, "Demo._ship._tcp.local", 33, 6 + 3);
  PutU16(rr, 0);
  PutU16(rr, 0);
  PutU16(rr, 4712);
  PutLabel(rr, "my");
  PutRecord(rr, "Demo._ship._tcp.local", 16, TxtRdata("ski=abc"));

  const Bytes msg = Response(2, 0, rr);

  const std::vector<MdnsDnsRecord> r = Records(msg);

  EXPECT_EQ(TypesOf(r), (std::vector<MdnsDnsRecordType>{kMdnsDnsRecordTxt}));
}

TEST(MdnsDnsRecordIteratorTest, ReportsATargetThatEndsWithACompressionPointerWithinItsData) {
  // "Demo" and a pointer to "_ship._tcp.local" at offset 12, which is the owner of the record before: the data is the
  // 5 bytes of the label and the 2 of the pointer, and the name they build is not inside the data
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 16, TxtRdata("x"));
  PutRecordHeader(rr, "_ship._tcp.local", 12, 7);
  PutLabel(rr, "Demo");
  PutPointer(rr, 12);

  const Bytes msg = Response(2, 0, rr);

  const std::vector<MdnsDnsRecord> r = Records(msg);

  ASSERT_EQ(TypesOf(r), (std::vector<MdnsDnsRecordType>{kMdnsDnsRecordTxt, kMdnsDnsRecordPtr}));
  EXPECT_EQ(TextOf(r[1].target), "Demo._ship._tcp.local");
}

TEST(MdnsDnsRecordIteratorTest, SkipsWhatItDoesNotReportAndKeepsGoing) {
  Bytes rr;
  PutRecord(rr, "myhost.local", 28, Bytes(16, 1));  // AAAA
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));

  const std::vector<MdnsDnsRecord> r = Records(Response(2, 0, rr));

  EXPECT_EQ(TypesOf(r), (std::vector<MdnsDnsRecordType>{kMdnsDnsRecordPtr}));
}

TEST(MdnsDnsRecordIteratorTest, SkipsTheQuestionSection) {
  Bytes msg;
  PutU16(msg, 0);
  PutU16(msg, 0x8400);
  PutU16(msg, 1);  // one question
  PutU16(msg, 1);
  PutU16(msg, 0);
  PutU16(msg, 0);
  PutName(msg, "_ship._tcp.local");
  PutU16(msg, 12);
  PutU16(msg, 1);
  PutRecord(msg, "_ship._tcp.local", 12, PtrRdata("Demo"));

  EXPECT_EQ(TypesOf(Records(msg)), (std::vector<MdnsDnsRecordType>{kMdnsDnsRecordPtr}));
}

TEST(MdnsDnsRecordIteratorTest, OnlyWalksTheRecordsTheHeaderCounts) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("One"));
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Two"));

  EXPECT_EQ(Records(Response(1, 0, rr)).size(), 1u);
  EXPECT_EQ(Records(Response(1, 1, rr)).size(), 2u);
  EXPECT_EQ(Records(Response(0, 0, rr)).size(), 0u);
}

TEST(MdnsDnsRecordIteratorTest, IgnoresAQueryAndMalformedPackets) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Demo"));

  EXPECT_TRUE(Records(Response(1, 0, rr, 0x0000)).empty());  // not a response

  Bytes truncated = Response(1, 0, rr);
  truncated.resize(truncated.size() - 6);
  EXPECT_TRUE(Records(truncated).empty());

  EXPECT_TRUE(Records(Bytes{0, 0, 0x84}).empty());  // shorter than the header

  MdnsDnsRecordIterator it;
  MdnsDnsRecordIteratorConstruct(&it, nullptr, 0);
  EXPECT_TRUE(MdnsDnsRecordIteratorIsDone(&it));
  EXPECT_EQ(MdnsDnsRecordIteratorGet(&it), nullptr);
}

TEST(MdnsDnsRecordIteratorTest, AMalformedRecordEndsTheWalk) {
  Bytes rr;
  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("One"));

  // The second record says it has more data than the packet has
  PutName(rr, "_ship._tcp.local");
  PutU16(rr, 12);
  PutU16(rr, 0x8001);
  rr.insert(rr.end(), {0, 0, 0x11, 0x94});
  PutU16(rr, 200);
  rr.push_back(1);

  PutRecord(rr, "_ship._tcp.local", 12, PtrRdata("Three"));

  const Bytes msg = Response(3, 0, rr);
  MdnsDnsRecordIterator it;
  MdnsDnsRecordIteratorConstruct(&it, msg.data(), msg.size());

  ASSERT_FALSE(MdnsDnsRecordIteratorIsDone(&it));
  EXPECT_EQ(MdnsDnsRecordIteratorGet(&it)->type, kMdnsDnsRecordPtr);

  MdnsDnsRecordIteratorNext(&it);
  EXPECT_TRUE(MdnsDnsRecordIteratorIsDone(&it));
  EXPECT_EQ(MdnsDnsRecordIteratorGet(&it), nullptr);

  // Next() on a finished walk does nothing
  MdnsDnsRecordIteratorNext(&it);
  EXPECT_TRUE(MdnsDnsRecordIteratorIsDone(&it));
}

TEST(MdnsDnsRecordIteratorTest, ReportsARecordWhoseNameCannotBeDecoded) {
  // The name of the record points to itself: its bytes are well formed, but it has no text
  Bytes loop;
  PutPointer(loop, 12);
  PutU16(loop, 1);
  PutU16(loop, 0x8001);
  loop.insert(loop.end(), {0, 0, 0x11, 0x94});
  PutU16(loop, 4);
  loop.insert(loop.end(), {1, 2, 3, 4});

  const Bytes msg                    = Response(0, 1, loop);
  const std::vector<MdnsDnsRecord> r = Records(msg);

  ASSERT_EQ(r.size(), 1u);
  EXPECT_EQ(TextOf(r[0].owner), "<malformed>");
}
