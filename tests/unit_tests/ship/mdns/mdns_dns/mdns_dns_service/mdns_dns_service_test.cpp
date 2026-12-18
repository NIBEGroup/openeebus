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
#include "src/ship/mdns/mdns_dns/mdns_dns_service.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>

#include "tests/unit_tests/memory_leak.inc"
#include "tests/unit_tests/ship/mdns/mdns_dns/mdns_dns_packet.h"

using namespace mdns_dns_test;

namespace {

class MdnsDnsServiceTest : public ::testing::Test {
 protected:
  void SetUp() override {
    service_ = MdnsDnsServiceCreate({Raw("Demo"), 4});
    ASSERT_NE(service_, nullptr);
  }

  void TearDown() override {
    MdnsDnsServiceDelete(service_);
    MdnsDnsServiceDelete(nullptr);

    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }

  MdnsDnsService* service_ = nullptr;
};

// A host name that is spelled out in a packet of its own
Bytes HostName(const std::string& host) {
  Bytes b;
  PutName(b, host);
  return b;
}

}  // namespace

TEST(MdnsDnsServiceCreateTest, KnowsOnlyTheInstanceName) {
  const std::string name        = "Heat pump v1.2";
  MdnsDnsService* const service = MdnsDnsServiceCreate({Raw(name), name.size()});
  ASSERT_NE(service, nullptr);

  EXPECT_STREQ(service->instance_name, "Heat pump v1.2");
  EXPECT_EQ(service->host, nullptr);
  EXPECT_EQ(service->txt, nullptr);
  EXPECT_EQ(service->port, 0);
  EXPECT_EQ(service->txt_len, 0);
  EXPECT_FALSE(service->has_srv);
  EXPECT_FALSE(service->has_txt);
  EXPECT_FALSE(service->has_ip);
  EXPECT_FALSE(MdnsDnsServiceIsComplete(service));

  MdnsDnsServiceDelete(service);
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsDnsServiceCreateTest, TakesTheLongestInstanceNameThatFits) {
  const std::string longest(MDNS_DNS_INSTANCE_NAME_SIZE - 1, 'n');
  MdnsDnsService* const service = MdnsDnsServiceCreate({Raw(longest), longest.size()});
  ASSERT_NE(service, nullptr);
  EXPECT_STREQ(service->instance_name, longest.c_str());

  MdnsDnsServiceDelete(service);
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsDnsServiceCreateTest, RejectsAnInvalidInstanceName) {
  const std::string too_long(MDNS_DNS_INSTANCE_NAME_SIZE, 'n');
  EXPECT_EQ(MdnsDnsServiceCreate({Raw(too_long), too_long.size()}), nullptr);
  EXPECT_EQ(MdnsDnsServiceCreate({Raw("x"), 0}), nullptr);
  EXPECT_EQ(MdnsDnsServiceCreate({nullptr, 1}), nullptr);

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsDnsServiceConstructTest, ConstructsInPlaceAndDestructFreesWhatItOwns) {
  MdnsDnsService service;
  ASSERT_TRUE(MdnsDnsServiceConstruct(&service, {Raw("Demo"), 4}));
  EXPECT_STREQ(service.instance_name, "Demo");
  EXPECT_EQ(service.host, nullptr);
  EXPECT_EQ(service.txt, nullptr);

  const Bytes txt = {1, 'a'};
  MdnsDnsServiceSetTxt(&service, txt.data(), txt.size());
  ASSERT_NE(service.txt, nullptr);

  MdnsDnsServiceDestruct(&service);
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsDnsServiceConstructTest, RejectsAnInvalidInstanceName) {
  MdnsDnsService service;
  const std::string too_long(MDNS_DNS_INSTANCE_NAME_SIZE, 'n');
  EXPECT_FALSE(MdnsDnsServiceConstruct(&service, {Raw(too_long), too_long.size()}));
  EXPECT_FALSE(MdnsDnsServiceConstruct(&service, {Raw("x"), 0}));
  EXPECT_FALSE(MdnsDnsServiceConstruct(&service, {nullptr, 1}));
}

TEST_F(MdnsDnsServiceTest, IsCompleteNeedsSrvTxtAndAddress) {
  service_->has_srv = true;
  EXPECT_FALSE(MdnsDnsServiceIsComplete(service_));
  service_->has_txt = true;
  EXPECT_FALSE(MdnsDnsServiceIsComplete(service_));
  service_->has_ip = true;
  EXPECT_TRUE(MdnsDnsServiceIsComplete(service_));
}

TEST_F(MdnsDnsServiceTest, SetSrvTakesTheHostAndThePort) {
  const Bytes msg        = HostName("myhost.local");
  const MdnsDnsName host = NameAt(msg);

  MdnsDnsServiceSetSrv(service_, &host, 4712);

  EXPECT_STREQ(service_->host, "myhost.local");
  EXPECT_EQ(service_->port, 4712);
  EXPECT_TRUE(service_->has_srv);
}

TEST_F(MdnsDnsServiceTest, SetSrvStoresALongHostInAStringOfItsSize) {
  const std::string label(60, 'h');
  const std::string host_text = label + "." + label + "." + label;  // 182 characters
  const Bytes msg             = HostName(host_text);
  const MdnsDnsName host      = NameAt(msg);

  MdnsDnsServiceSetSrv(service_, &host, 1);

  EXPECT_STREQ(service_->host, host_text.c_str());
  EXPECT_TRUE(service_->has_srv);
}

TEST_F(MdnsDnsServiceTest, SetSrvKeepsTheStoredHostIfTheNewNameIsTooLong) {
  const Bytes first       = HostName("myhost.local");
  const MdnsDnsName known = NameAt(first);
  MdnsDnsServiceSetSrv(service_, &known, 1);

  // Five labels of 60 bytes: longer than a name can be
  const std::string label(60, 'h');
  const Bytes second         = HostName(label + "." + label + "." + label + "." + label + "." + label);
  const MdnsDnsName too_long = NameAt(second);
  MdnsDnsServiceSetSrv(service_, &too_long, 2);

  EXPECT_STREQ(service_->host, "myhost.local");
  EXPECT_EQ(service_->port, 1);
}

TEST_F(MdnsDnsServiceTest, SetSrvReplacesTheHostWhateverItsLength) {
  const Bytes first       = HostName("myhost.local");
  const MdnsDnsName known = NameAt(first);
  MdnsDnsServiceSetSrv(service_, &known, 1);

  const Bytes same            = HostName("yourhost.loc");  // the same length
  const MdnsDnsName same_name = NameAt(same);
  MdnsDnsServiceSetSrv(service_, &same_name, 2);
  EXPECT_STREQ(service_->host, "yourhost.loc");
  EXPECT_EQ(service_->port, 2);

  const Bytes longer            = HostName("a-much-longer-hostname.local");
  const MdnsDnsName longer_name = NameAt(longer);
  MdnsDnsServiceSetSrv(service_, &longer_name, 3);
  EXPECT_STREQ(service_->host, "a-much-longer-hostname.local");
  EXPECT_EQ(service_->port, 3);
}

TEST_F(MdnsDnsServiceTest, SetSrvIgnoresAMalformedHost) {
  Bytes loop;
  PutPointer(loop, 0);
  const MdnsDnsName host = NameAt(loop);

  MdnsDnsServiceSetSrv(service_, &host, 4712);

  EXPECT_FALSE(service_->has_srv);
  EXPECT_EQ(service_->port, 0);
}

TEST_F(MdnsDnsServiceTest, SetTxtCopiesTheRecordIntoABufferOfItsSize) {
  const Bytes txt = {7, 's', 'k', 'i', '=', 'a', 'b', 'c'};
  MdnsDnsServiceSetTxt(service_, txt.data(), txt.size());

  EXPECT_TRUE(service_->has_txt);
  EXPECT_EQ(service_->txt_len, txt.size());
  EXPECT_EQ(Bytes(service_->txt, service_->txt + txt.size()), txt);
}

TEST_F(MdnsDnsServiceTest, SetTxtReplacesTheRecordWhateverItsLength) {
  const Bytes first = {7, 's', 'k', 'i', '=', 'a', 'b', 'c'};
  MdnsDnsServiceSetTxt(service_, first.data(), first.size());

  const Bytes same = {7, 's', 'k', 'i', '=', 'x', 'y', 'z'};
  MdnsDnsServiceSetTxt(service_, same.data(), same.size());
  EXPECT_EQ(Bytes(service_->txt, service_->txt + same.size()), same);

  const Bytes longer = {11, 's', 'k', 'i', '=', 'a', 'b', 'c', 'd', 'e', 'f'};
  MdnsDnsServiceSetTxt(service_, longer.data(), longer.size());
  EXPECT_EQ(service_->txt_len, longer.size());
  EXPECT_EQ(Bytes(service_->txt, service_->txt + longer.size()), longer);
}

TEST_F(MdnsDnsServiceTest, SetTxtIgnoresAnEmptyAndAnOversizedRecordAndKeepsTheStoredOne) {
  const Bytes txt = {7, 's', 'k', 'i', '=', 'a', 'b', 'c'};
  MdnsDnsServiceSetTxt(service_, txt.data(), txt.size());

  MdnsDnsServiceSetTxt(service_, txt.data(), 0);
  const Bytes huge(MDNS_DNS_MAX_TXT_SIZE + 1, 'x');
  MdnsDnsServiceSetTxt(service_, huge.data(), huge.size());

  EXPECT_EQ(service_->txt_len, txt.size());
  EXPECT_EQ(Bytes(service_->txt, service_->txt + txt.size()), txt);
}

TEST_F(MdnsDnsServiceTest, SetTxtTakesARecordOfTheLargestSize) {
  const Bytes largest(MDNS_DNS_MAX_TXT_SIZE, 'x');
  MdnsDnsServiceSetTxt(service_, largest.data(), largest.size());

  EXPECT_TRUE(service_->has_txt);
  EXPECT_EQ(service_->txt_len, MDNS_DNS_MAX_TXT_SIZE);
}

TEST_F(MdnsDnsServiceTest, TakeUpdateNeedsSrvAndTxtAndTellsEachChangeOnce) {
  const Bytes host_msg   = HostName("myhost.local");
  const MdnsDnsName host = NameAt(host_msg);
  const Bytes txt        = {7, 's', 'k', 'i', '=', 'a', 'b', 'c'};
  const uint8_t ip[4]    = {192, 168, 0, 7};

  EXPECT_FALSE(MdnsDnsServiceTakeUpdate(service_));

  // Not enough to report yet, but the news is kept
  MdnsDnsServiceSetSrv(service_, &host, 4712);
  EXPECT_FALSE(MdnsDnsServiceTakeUpdate(service_));

  MdnsDnsServiceSetTxt(service_, txt.data(), txt.size());
  EXPECT_TRUE(MdnsDnsServiceTakeUpdate(service_));
  EXPECT_FALSE(MdnsDnsServiceTakeUpdate(service_));

  // The address that arrives later is news again
  MdnsDnsServiceSetAddress(service_, ip);
  EXPECT_TRUE(MdnsDnsServiceTakeUpdate(service_));
  EXPECT_FALSE(MdnsDnsServiceTakeUpdate(service_));
}

TEST_F(MdnsDnsServiceTest, RecordsThatRepeatWhatTheServiceHasAreNotNews) {
  const Bytes host_msg   = HostName("myhost.local");
  const MdnsDnsName host = NameAt(host_msg);
  const Bytes txt        = {7, 's', 'k', 'i', '=', 'a', 'b', 'c'};
  const uint8_t ip[4]    = {192, 168, 0, 7};

  MdnsDnsServiceSetSrv(service_, &host, 4712);
  MdnsDnsServiceSetTxt(service_, txt.data(), txt.size());
  MdnsDnsServiceSetAddress(service_, ip);
  ASSERT_TRUE(MdnsDnsServiceTakeUpdate(service_));

  const size_t heap_with_the_service = heap_used;

  MdnsDnsServiceSetSrv(service_, &host, 4712);
  MdnsDnsServiceSetTxt(service_, txt.data(), txt.size());
  MdnsDnsServiceSetAddress(service_, ip);

  EXPECT_FALSE(MdnsDnsServiceTakeUpdate(service_));
  EXPECT_EQ(heap_used, heap_with_the_service);  // and nothing was allocated for them
}

TEST_F(MdnsDnsServiceTest, ARecordThatChangesWhatTheServiceHasIsNews) {
  const Bytes host_msg   = HostName("myhost.local");
  const MdnsDnsName host = NameAt(host_msg);
  const Bytes txt        = {7, 's', 'k', 'i', '=', 'a', 'b', 'c'};
  const Bytes other_txt  = {7, 's', 'k', 'i', '=', 'a', 'b', 'd'};
  const uint8_t ip[4]    = {192, 168, 0, 7};
  const uint8_t other[4] = {192, 168, 0, 8};

  MdnsDnsServiceSetSrv(service_, &host, 4712);
  MdnsDnsServiceSetTxt(service_, txt.data(), txt.size());
  MdnsDnsServiceSetAddress(service_, ip);
  ASSERT_TRUE(MdnsDnsServiceTakeUpdate(service_));

  MdnsDnsServiceSetSrv(service_, &host, 4713);  // the port
  EXPECT_TRUE(MdnsDnsServiceTakeUpdate(service_));

  MdnsDnsServiceSetTxt(service_, other_txt.data(), other_txt.size());
  EXPECT_TRUE(MdnsDnsServiceTakeUpdate(service_));

  MdnsDnsServiceSetAddress(service_, other);
  EXPECT_TRUE(MdnsDnsServiceTakeUpdate(service_));
}

TEST_F(MdnsDnsServiceTest, ANewHostDropsTheAddressOfTheFormerOne) {
  const Bytes host_msg   = HostName("myhost.local");
  const MdnsDnsName host = NameAt(host_msg);
  const Bytes txt        = {7, 's', 'k', 'i', '=', 'a', 'b', 'c'};
  const uint8_t ip[4]    = {192, 168, 0, 7};

  MdnsDnsServiceSetSrv(service_, &host, 4712);
  MdnsDnsServiceSetTxt(service_, txt.data(), txt.size());
  MdnsDnsServiceSetAddress(service_, ip);
  ASSERT_TRUE(MdnsDnsServiceIsComplete(service_));
  ASSERT_TRUE(MdnsDnsServiceTakeUpdate(service_));

  const Bytes other_msg   = HostName("other.local");
  const MdnsDnsName other = NameAt(other_msg);
  MdnsDnsServiceSetSrv(service_, &other, 4712);

  // The new host has no address yet, so the service is not complete and is not published with the old address
  EXPECT_FALSE(service_->has_ip);
  EXPECT_FALSE(MdnsDnsServiceIsComplete(service_));

  // The A record of the new host completes it
  const uint8_t other_ip[4] = {192, 168, 0, 8};
  MdnsDnsServiceSetAddress(service_, other_ip);
  EXPECT_TRUE(MdnsDnsServiceIsComplete(service_));
  EXPECT_EQ(Bytes(service_->ip, service_->ip + 4), (Bytes{192, 168, 0, 8}));
}

TEST_F(MdnsDnsServiceTest, TheSameHostKeepsTheAddress) {
  const Bytes host_msg   = HostName("myhost.local");
  const MdnsDnsName host = NameAt(host_msg);
  const uint8_t ip[4]    = {192, 168, 0, 7};

  MdnsDnsServiceSetSrv(service_, &host, 4712);
  MdnsDnsServiceSetAddress(service_, ip);

  // Another port is still the same host, and so is the same name in another case
  MdnsDnsServiceSetSrv(service_, &host, 4713);
  EXPECT_TRUE(service_->has_ip);

  const Bytes upper_msg   = HostName("MYHOST.LOCAL");
  const MdnsDnsName upper = NameAt(upper_msg);
  MdnsDnsServiceSetSrv(service_, &upper, 4714);
  EXPECT_TRUE(service_->has_ip);
}

TEST_F(MdnsDnsServiceTest, ARejectedHostKeepsTheAddress) {
  const Bytes host_msg   = HostName("myhost.local");
  const MdnsDnsName host = NameAt(host_msg);
  const uint8_t ip[4]    = {192, 168, 0, 7};

  MdnsDnsServiceSetSrv(service_, &host, 4712);
  MdnsDnsServiceSetAddress(service_, ip);

  // The stored host stays, so does its address
  Bytes loop;
  PutPointer(loop, 0);
  const MdnsDnsName malformed = NameAt(loop);
  MdnsDnsServiceSetSrv(service_, &malformed, 1);
  EXPECT_TRUE(service_->has_ip);
  EXPECT_STREQ(service_->host, "myhost.local");
}

TEST_F(MdnsDnsServiceTest, SetAddressTakesTheIpv4Address) {
  const uint8_t ip[4] = {192, 168, 0, 7};
  MdnsDnsServiceSetAddress(service_, ip);

  EXPECT_TRUE(service_->has_ip);
  EXPECT_EQ(Bytes(service_->ip, service_->ip + 4), (Bytes{192, 168, 0, 7}));
}

TEST_F(MdnsDnsServiceTest, HasHostNeedsTheSrvAndTheSameHostName) {
  const Bytes host_msg   = HostName("myhost.local");
  const MdnsDnsName host = NameAt(host_msg);
  EXPECT_FALSE(MdnsDnsServiceHasHost(service_, &host));  // no SRV yet

  MdnsDnsServiceSetSrv(service_, &host, 4712);
  EXPECT_TRUE(MdnsDnsServiceHasHost(service_, &host));

  const Bytes other_msg   = HostName("other.local");
  const MdnsDnsName other = NameAt(other_msg);
  EXPECT_FALSE(MdnsDnsServiceHasHost(service_, &other));
}

TEST_F(MdnsDnsServiceTest, HasHostIgnoresTheCaseOfTheHostNameAndKeepsTheStoredText) {
  const Bytes host_msg   = HostName("MyHost.local");
  const MdnsDnsName host = NameAt(host_msg);
  MdnsDnsServiceSetSrv(service_, &host, 4712);

  const Bytes upper_msg   = HostName("MYHOST.LOCAL");
  const MdnsDnsName upper = NameAt(upper_msg);
  EXPECT_TRUE(MdnsDnsServiceHasHost(service_, &upper));

  // The same SRV again in another case is no change, and the host stays as it was first announced
  MdnsDnsServiceSetSrv(service_, &upper, 4712);
  EXPECT_STREQ(service_->host, "MyHost.local");
}
