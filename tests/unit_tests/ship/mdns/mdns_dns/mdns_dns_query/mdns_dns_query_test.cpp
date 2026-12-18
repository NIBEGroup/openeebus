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
#include "src/ship/mdns/mdns_dns/mdns_dns_query.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "tests/unit_tests/ship/mdns/mdns_dns/mdns_dns_packet.h"

using namespace mdns_dns_test;

TEST(MdnsDnsQueryTest, PtrQueryAsksForShipService) {
  uint8_t buf[64];
  const size_t len = MdnsDnsBuildPtrQuery(buf, sizeof(buf));

  Bytes expected = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
  PutName(expected, "_ship._tcp.local");
  PutU16(expected, 12);  // PTR
  PutU16(expected, 1);   // IN
  EXPECT_EQ(Bytes(buf, buf + len), expected);
}

TEST(MdnsDnsQueryTest, PtrQueryNeedsRoomForThePacket) {
  uint8_t buf[16];
  EXPECT_EQ(MdnsDnsBuildPtrQuery(buf, sizeof(buf)), 0u);
}

TEST(MdnsDnsQueryTest, ResolveQueryAsksForTheInstance) {
  uint8_t buf[128];
  const size_t len = MdnsDnsBuildResolveQuery(buf, sizeof(buf), "Demo (2)");

  Bytes expected = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
  PutName(expected, "Demo (2)._ship._tcp.local");
  PutU16(expected, 255);  // ANY
  PutU16(expected, 1);    // IN
  EXPECT_EQ(Bytes(buf, buf + len), expected);
}

TEST(MdnsDnsQueryTest, ResolveQueryRejectsBadNamesAndSmallBuffers) {
  uint8_t buf[128];
  EXPECT_EQ(MdnsDnsBuildResolveQuery(buf, sizeof(buf), nullptr), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQuery(NULL, 0, nullptr), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQuery(buf, sizeof(buf), ""), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQuery(buf, sizeof(buf), std::string(64, 'a').c_str()), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQuery(buf, 20, "Demo"), 0u);
}

TEST(MdnsDnsQueryTest, HostAddressQueryEncodesEveryLabel) {
  uint8_t buf[128];
  Bytes expected = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
  PutName(expected, "myhost.local");
  PutU16(expected, 1);  // A
  PutU16(expected, 1);  // IN

  size_t len = MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), "myhost.local");
  EXPECT_EQ(Bytes(buf, buf + len), expected);

  len = MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), "myhost.local.");
  EXPECT_EQ(Bytes(buf, buf + len), expected);
}

TEST(MdnsDnsQueryTest, HostAddressQueryRejectsLongLabelsAndSmallBuffers) {
  uint8_t buf[128];
  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), (std::string(64, 'a') + ".local").c_str()), 0u);
  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(buf, 16, "myhost.local"), 0u);
}

TEST(MdnsDnsQueryTest, HostAddressQueryRejectsMalformedNames) {
  uint8_t buf[128];

  const char* const bad_names[] = {"", ".", "..", ".local", "host..local", "host.local..", "host...", "..host"};
  for (const char* name : bad_names) {
    EXPECT_EQ(MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), name), 0u) << '"' << name << '"';
    EXPECT_EQ(MdnsDnsBuildHostAddressQuery(nullptr, 0, name), 0u) << '"' << name << '"';
  }

  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), nullptr), 0u);
  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(nullptr, 0, nullptr), 0u);
}

TEST(MdnsDnsQueryTest, HostAddressQueryAcceptsASingleLabelAndATrailingDot) {
  uint8_t buf[128];

  EXPECT_GT(MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), "myhost"), 0u);
  EXPECT_EQ(
      MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), "myhost."),
      MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), "myhost")
  );
}

TEST(MdnsDnsQueryTest, NullBufferGivesThePacketLength) {
  uint8_t buf[128];

  EXPECT_EQ(MdnsDnsBuildPtrQuery(NULL, 0), MdnsDnsBuildPtrQuery(buf, sizeof(buf)));
  EXPECT_EQ(MdnsDnsBuildResolveQuery(NULL, 0, "Demo (2)"), MdnsDnsBuildResolveQuery(buf, sizeof(buf), "Demo (2)"));
  EXPECT_EQ(
      MdnsDnsBuildHostAddressQuery(NULL, 0, "myhost.local"),
      MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), "myhost.local")
  );
  EXPECT_EQ(
      MdnsDnsBuildHostAddressQuery(NULL, 0, "myhost.local."),
      MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), "myhost.local.")
  );
}

TEST(MdnsDnsQueryTest, NullBufferStillRejectsBadNames) {
  EXPECT_EQ(MdnsDnsBuildResolveQuery(NULL, 0, ""), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQuery(NULL, 0, std::string(64, 'a').c_str()), 0u);
  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(NULL, 0, (std::string(64, 'a') + ".local").c_str()), 0u);
}

TEST(MdnsDnsQueryTest, ExactlyTheMeasuredSizeFitsAndOneByteLessDoesNot) {
  uint8_t buf[256];

  const size_t ptr_len = MdnsDnsBuildPtrQuery(nullptr, 0);
  EXPECT_EQ(MdnsDnsBuildPtrQuery(buf, ptr_len), ptr_len);
  EXPECT_EQ(MdnsDnsBuildPtrQuery(buf, ptr_len - 1), 0u);

  const size_t resolve_len = MdnsDnsBuildResolveQuery(nullptr, 0, "Demo (2)");
  EXPECT_EQ(MdnsDnsBuildResolveQuery(buf, resolve_len, "Demo (2)"), resolve_len);
  EXPECT_EQ(MdnsDnsBuildResolveQuery(buf, resolve_len - 1, "Demo (2)"), 0u);

  const size_t host_len = MdnsDnsBuildHostAddressQuery(nullptr, 0, "myhost.local");
  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(buf, host_len, "myhost.local"), host_len);
  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(buf, host_len - 1, "myhost.local"), 0u);
}

TEST(MdnsDnsQueryTest, HostAddressQueryAcceptsTheLongestLabelAndRejectsOneMore) {
  uint8_t buf[256];

  const std::string longest(63, 'h');
  EXPECT_GT(MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), (longest + ".local").c_str()), 0u);
  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(buf, sizeof(buf), ((longest + "h") + ".local").c_str()), 0u);
  EXPECT_EQ(MdnsDnsBuildHostAddressQuery(nullptr, 0, ((longest + "h") + ".local").c_str()), 0u);
}

TEST(MdnsDnsQueryTest, ResolveQueryAcceptsTheLongestInstanceNameAndRejectsOneMore) {
  uint8_t buf[256];

  const std::string longest(MDNS_DNS_MAX_LABEL_LEN, 'n');
  EXPECT_GT(MdnsDnsBuildResolveQuery(buf, sizeof(buf), longest.c_str()), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQuery(buf, sizeof(buf), (longest + "n").c_str()), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQuery(nullptr, 0, (longest + "n").c_str()), 0u);
}

TEST(MdnsDnsQueryTest, PtrQueryForServiceAsksForThatService) {
  uint8_t buf[128];
  const size_t len = MdnsDnsBuildPtrQueryForService(buf, sizeof(buf), "_shippairing._tcp.local");

  Bytes expected = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
  PutName(expected, "_shippairing._tcp.local");
  PutU16(expected, 12);  // PTR
  PutU16(expected, 1);   // IN
  EXPECT_EQ(Bytes(buf, buf + len), expected);
}

TEST(MdnsDnsQueryTest, PtrQueryForServiceOfShipEqualsThePtrQuery) {
  uint8_t a[64];
  uint8_t b[64];
  const size_t la = MdnsDnsBuildPtrQuery(a, sizeof(a));
  const size_t lb = MdnsDnsBuildPtrQueryForService(b, sizeof(b), "_ship._tcp.local");
  EXPECT_EQ(Bytes(a, a + la), Bytes(b, b + lb));
}

TEST(MdnsDnsQueryTest, PtrQueryForServiceRejectsBadNamesAndSmallBuffers) {
  uint8_t buf[128];
  EXPECT_EQ(MdnsDnsBuildPtrQueryForService(buf, sizeof(buf), nullptr), 0u);
  EXPECT_EQ(MdnsDnsBuildPtrQueryForService(buf, sizeof(buf), ""), 0u);
  EXPECT_EQ(MdnsDnsBuildPtrQueryForService(buf, 20, "_shippairing._tcp.local"), 0u);
}

TEST(MdnsDnsQueryTest, ResolveQueryForServiceAsksForTheInstance) {
  uint8_t buf[128];
  const size_t len = MdnsDnsBuildResolveQueryForService(buf, sizeof(buf), "Control Unit #1", "_shippairing._tcp.local");

  Bytes expected = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
  PutName(expected, "Control Unit #1._shippairing._tcp.local");
  PutU16(expected, 255);  // ANY
  PutU16(expected, 1);    // IN
  EXPECT_EQ(Bytes(buf, buf + len), expected);
}

TEST(MdnsDnsQueryTest, ResolveQueryForServiceRejectsBadNamesAndSmallBuffers) {
  uint8_t buf[128];
  EXPECT_EQ(MdnsDnsBuildResolveQueryForService(buf, sizeof(buf), nullptr, "_shippairing._tcp.local"), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQueryForService(buf, sizeof(buf), "Demo", nullptr), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQueryForService(buf, sizeof(buf), "", "_shippairing._tcp.local"), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQueryForService(buf, sizeof(buf), std::string(64, 'a').c_str(), "_s._tcp.local"), 0u);
  EXPECT_EQ(MdnsDnsBuildResolveQueryForService(buf, 20, "Demo", "_shippairing._tcp.local"), 0u);
}
