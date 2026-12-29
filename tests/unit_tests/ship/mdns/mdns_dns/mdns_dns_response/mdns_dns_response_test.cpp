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
#include "src/ship/mdns/mdns_dns/mdns_dns_response.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "tests/unit_tests/ship/mdns/mdns_dns/mdns_dns_packet.h"

using namespace mdns_dns_test;

namespace {

const uint8_t kIp[4]   = {192, 168, 0, 78};
const uint8_t kTxt[]   = {5, 'a', '=', 'b', 'c', 'd'};
const char kInstance[] = "Demo (2)";
const char kService[]  = "_ship._tcp.local";

MdnsDnsServiceResponse Withdraw(const uint8_t* txt, size_t txt_len, const uint8_t* ip) {
  MdnsDnsServiceResponse response = {};  // The TTLs stay zero: the goodbye

  response.instance_name = kInstance;
  response.service_name  = kService;
  response.host_name     = "NIBE-1";
  response.port          = 4712;
  response.txt           = txt;
  response.txt_len       = txt_len;
  response.ip            = ip;
  return response;
}

// A record header as the goodbye writes it: owner, type, class, a TTL of zero and the length of the data
void PutResponseRecord(
    Bytes& b,
    const Bytes& owner,
    uint16_t type,
    uint16_t cls,
    const Bytes& rdata,
    uint32_t ttl = 0
) {
  b.insert(b.end(), owner.begin(), owner.end());
  PutU16(b, type);
  PutU16(b, cls);
  b.insert(
      b.end(),
      {static_cast<uint8_t>(ttl >> 24),
       static_cast<uint8_t>(ttl >> 16),
       static_cast<uint8_t>(ttl >> 8),
       static_cast<uint8_t>(ttl)}
  );
  PutU16(b, static_cast<uint16_t>(rdata.size()));
  b.insert(b.end(), rdata.begin(), rdata.end());
}

Bytes InstanceName() {
  Bytes n;
  PutLabel(n, kInstance);
  Bytes rest;
  PutName(rest, kService);
  n.insert(n.end(), rest.begin(), rest.end());
  return n;
}

Bytes HostName() {
  Bytes n;
  PutLabel(n, "NIBE-1");
  PutName(n, "local");
  return n;
}

Bytes Expected(bool with_ip, const Bytes& txt_rdata, uint32_t ttl = 0, uint32_t host_ttl = 0) {
  Bytes expected = {0, 0, 0x84, 0, 0, 0, 0, static_cast<uint8_t>(with_ip ? 4 : 3), 0, 0, 0, 0};

  Bytes service;
  PutName(service, kService);
  PutResponseRecord(expected, service, 12, 0x0001, InstanceName(), ttl);  // PTR: shared, no cache flush

  Bytes srv = {0, 0, 0, 0, 0x12, 0x68};  // Priority, weight and port 4712

  const Bytes host = HostName();
  srv.insert(srv.end(), host.begin(), host.end());
  PutResponseRecord(expected, InstanceName(), 33, 0x8001, srv, ttl);
  PutResponseRecord(expected, InstanceName(), 16, 0x8001, txt_rdata, ttl);

  if (with_ip) {
    PutResponseRecord(expected, host, 1, 0x8001, Bytes(kIp, kIp + 4), host_ttl);
  }

  return expected;
}

}  // namespace

TEST(MdnsDnsServiceResponseTest, WithdrawsPtrSrvTxtAndAddressWithZeroTtl) {
  const MdnsDnsServiceResponse response = Withdraw(kTxt, sizeof(kTxt), kIp);

  uint8_t buf[256];
  const size_t len = MdnsDnsBuildServiceResponse(buf, sizeof(buf), &response);

  EXPECT_EQ(Bytes(buf, buf + len), Expected(true, Bytes(kTxt, kTxt + sizeof(kTxt))));
}

TEST(MdnsDnsServiceResponseTest, LeavesTheAddressOutWithoutAnIp) {
  const MdnsDnsServiceResponse response = Withdraw(kTxt, sizeof(kTxt), nullptr);

  uint8_t buf[256];
  const size_t len = MdnsDnsBuildServiceResponse(buf, sizeof(buf), &response);

  EXPECT_EQ(Bytes(buf, buf + len), Expected(false, Bytes(kTxt, kTxt + sizeof(kTxt))));
}

TEST(MdnsDnsServiceResponseTest, AnEmptyTxtRecordHoldsOneEmptyString) {
  const MdnsDnsServiceResponse response = Withdraw(nullptr, 0, kIp);

  uint8_t buf[256];
  const size_t len = MdnsDnsBuildServiceResponse(buf, sizeof(buf), &response);

  EXPECT_EQ(Bytes(buf, buf + len), Expected(true, Bytes{0}));
}

TEST(MdnsDnsServiceResponseTest, ANullBufferMeasuresThePacket) {
  const MdnsDnsServiceResponse response = Withdraw(kTxt, sizeof(kTxt), kIp);

  uint8_t buf[256];
  EXPECT_EQ(
      MdnsDnsBuildServiceResponse(nullptr, 0, &response),
      MdnsDnsBuildServiceResponse(buf, sizeof(buf), &response)
  );
}

TEST(MdnsDnsServiceResponseTest, ALargeTxtRecordIsCarriedWhole) {
  std::vector<uint8_t> txt;
  for (int i = 0; i < 6; i++) {
    txt.push_back(63);
    txt.insert(txt.end(), 63, 'x');
  }

  const MdnsDnsServiceResponse response = Withdraw(txt.data(), txt.size(), kIp);

  std::vector<uint8_t> buf(MdnsDnsBuildServiceResponse(nullptr, 0, &response));
  ASSERT_GT(buf.size(), txt.size());
  EXPECT_EQ(MdnsDnsBuildServiceResponse(buf.data(), buf.size(), &response), buf.size());
  EXPECT_EQ(Bytes(buf.begin(), buf.end()), Expected(true, Bytes(txt.begin(), txt.end())));
}

TEST(MdnsDnsServiceResponseTest, RejectsASmallBufferAndBadArguments) {
  const MdnsDnsServiceResponse response = Withdraw(kTxt, sizeof(kTxt), kIp);

  uint8_t buf[256];
  EXPECT_EQ(MdnsDnsBuildServiceResponse(buf, 20, &response), 0u);
  EXPECT_EQ(MdnsDnsBuildServiceResponse(buf, sizeof(buf), nullptr), 0u);

  MdnsDnsServiceResponse bad = response;
  bad.instance_name          = "";
  EXPECT_EQ(MdnsDnsBuildServiceResponse(buf, sizeof(buf), &bad), 0u);

  bad           = response;
  bad.host_name = nullptr;
  EXPECT_EQ(MdnsDnsBuildServiceResponse(buf, sizeof(buf), &bad), 0u);

  bad              = response;
  bad.service_name = "_ship..local";
  EXPECT_EQ(MdnsDnsBuildServiceResponse(buf, sizeof(buf), &bad), 0u);

  const std::string long_label(64, 'a');
  bad               = response;
  bad.instance_name = long_label.c_str();
  EXPECT_EQ(MdnsDnsBuildServiceResponse(buf, sizeof(buf), &bad), 0u);
}
