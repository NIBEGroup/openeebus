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
#include "src/ship/mdns/mdns_dns/mdns_dns_question.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "tests/unit_tests/ship/mdns/mdns_dns/mdns_dns_packet.h"

using namespace mdns_dns_test;

namespace {

const char kService[]  = "_shippairing._tcp.local";
const char kInstance[] = "Demo (2)";

constexpr uint16_t kPtr = 12;
constexpr uint16_t kSrv = 33;
constexpr uint16_t kTxt = 16;
constexpr uint16_t kA   = 1;
constexpr uint16_t kAny = 255;

Bytes Header(uint16_t questions, uint8_t flags = 0) {
  Bytes h = {0, 0, flags, 0};
  PutU16(h, questions);
  h.insert(h.end(), {0, 0, 0, 0, 0, 0});
  return h;
}

void PutQuestion(Bytes& b, const std::string& name, uint16_t type, uint16_t qclass = 1) {
  PutName(b, name);
  PutU16(b, type);
  PutU16(b, qclass);
}

void PutInstanceQuestion(Bytes& b, const std::string& instance, uint16_t type, uint16_t qclass = 1) {
  PutLabel(b, instance);
  PutName(b, kService);
  PutU16(b, type);
  PutU16(b, qclass);
}

bool Asks(const Bytes& q) {
  return MdnsDnsQueryAsksForService(q.data(), q.size(), kService, kInstance);
}

}  // namespace

TEST(MdnsDnsQuestionTest, APtrQueryForTheServiceAsks) {
  Bytes q = Header(1);
  PutQuestion(q, kService, kPtr);
  EXPECT_TRUE(Asks(q));
}

TEST(MdnsDnsQuestionTest, AnAnyQueryAndTheUnicastBitAsk) {
  Bytes q = Header(1);
  PutQuestion(q, "_SHIPPAIRING._tcp.local", kAny, 0x8001);
  EXPECT_TRUE(Asks(q));
}

TEST(MdnsDnsQuestionTest, SrvAndTxtQueriesForTheInstanceAsk) {
  Bytes srv = Header(1);
  PutInstanceQuestion(srv, kInstance, kSrv);
  EXPECT_TRUE(Asks(srv));

  Bytes txt = Header(1);
  PutInstanceQuestion(txt, "demo (2)", kTxt);
  EXPECT_TRUE(Asks(txt));
}

TEST(MdnsDnsQuestionTest, OtherQuestionsDoNotAsk) {
  Bytes ship = Header(1);
  PutQuestion(ship, "_ship._tcp.local", kPtr);
  EXPECT_FALSE(Asks(ship));

  Bytes other_instance = Header(1);
  PutInstanceQuestion(other_instance, "Other", kSrv);
  EXPECT_FALSE(Asks(other_instance));

  Bytes address = Header(1);
  PutQuestion(address, "host.local", kA);
  EXPECT_FALSE(Asks(address));

  Bytes ptr_of_instance = Header(1);
  PutInstanceQuestion(ptr_of_instance, kInstance, kPtr);
  EXPECT_FALSE(Asks(ptr_of_instance));

  Bytes wrong_class = Header(1);
  PutQuestion(wrong_class, kService, kPtr, 3);
  EXPECT_FALSE(Asks(wrong_class));
}

TEST(MdnsDnsQuestionTest, TheSecondQuestionIsLookedAtToo) {
  Bytes q = Header(2);
  PutQuestion(q, "_ship._tcp.local", kPtr);
  PutQuestion(q, kService, kPtr);
  EXPECT_TRUE(Asks(q));
}

TEST(MdnsDnsQuestionTest, AResponseAndOtherOpcodesAskForNothing) {
  Bytes response = Header(1, 0x80);
  PutQuestion(response, kService, kPtr);
  EXPECT_FALSE(Asks(response));

  Bytes status = Header(1, 0x10);  // Opcode 2
  PutQuestion(status, kService, kPtr);
  EXPECT_FALSE(Asks(status));
}

TEST(MdnsDnsQuestionTest, MalformedPacketsAskForNothing) {
  EXPECT_FALSE(MdnsDnsQueryAsksForService(nullptr, 0, kService, kInstance));

  Bytes too_short = Header(1);
  too_short.resize(8);
  EXPECT_FALSE(Asks(too_short));

  Bytes cut_off = Header(1);
  PutQuestion(cut_off, kService, kPtr);
  cut_off.resize(cut_off.size() - 3);
  EXPECT_FALSE(Asks(cut_off));

  Bytes more_than_there_are = Header(3);
  PutQuestion(more_than_there_are, "_ship._tcp.local", kPtr);
  EXPECT_FALSE(Asks(more_than_there_are));
}

TEST(MdnsDnsQuestionTest, AMalformedQuestionAfterAMatchingOneIsNotLookedAt) {
  Bytes q = Header(2);
  PutQuestion(q, kService, kPtr);
  PutQuestion(q, "_ship._tcp.local", kPtr);
  q.resize(q.size() - 3);
  EXPECT_TRUE(Asks(q));
}

TEST(MdnsDnsQuestionTest, ACompressedNameIsFollowed) {
  // The second question names the service with a pointer to the name of the first
  Bytes q = Header(2);
  PutLabel(q, "Other");
  const size_t service_offset = q.size();
  PutName(q, kService);
  PutU16(q, kSrv);
  PutU16(q, 1);
  PutPointer(q, static_cast<uint16_t>(service_offset));
  PutU16(q, kPtr);
  PutU16(q, 1);

  EXPECT_TRUE(Asks(q));
}
