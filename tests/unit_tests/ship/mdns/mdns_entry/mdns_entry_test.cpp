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
#include "src/ship/api/mdns_entry.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>
#include <string_view>

#include "src/common/string_util.h"
#include "tests/unit_tests/memory_leak.inc"
#include "tests/unit_tests/string_ptr.h"

using namespace std::literals;

using MdnsEntryPtr = std::unique_ptr<MdnsEntry, decltype(&MdnsEntryDelete)>;

struct UriDeleter {
  void operator()(const char* p) const {
    StringDelete(const_cast<char*>(p));
  }
};
using UriPtr = std::unique_ptr<const char, UriDeleter>;

/**
 * Marker for txt record size to automatically detect size
 */
static const size_t kTxtRecordSizeAuto = 0xFFFFFFFF;

struct MdnsEntrySetResolveInfoTestInput {
  std::string_view description;

  std::string_view txt_record;
  size_t txt_record_size = kTxtRecordSizeAuto;

  EebusError ret = kEebusErrorOk;

  StringPtr txtvers = nullptr;
  StringPtr id      = nullptr;
  StringPtr path    = nullptr;
  StringPtr ski     = nullptr;
  StringPtr reg     = nullptr;
  StringPtr brand   = nullptr;
  StringPtr type    = nullptr;
  StringPtr model   = nullptr;
};

std::ostream& operator<<(std::ostream& os, MdnsEntrySetResolveInfoTestInput test_input) {
  return os << test_input.description;
}

class MdnsEntrySetResolveInfoTests : public ::testing::TestWithParam<MdnsEntrySetResolveInfoTestInput> {};

TEST_P(MdnsEntrySetResolveInfoTests, MdnsEntrySetResolveInfoTests) {
  // Arrange: Initialize the mDNS entry instance
  MdnsEntryPtr mdns_entry{MdnsEntryCreate("test_name", ".local", 0), &MdnsEntryDelete};

  // Act: Run the mDNS txt record parsing procedure
  const char* const txt_record = GetParam().txt_record.data();
  size_t txt_record_size       = GetParam().txt_record_size;
  if (txt_record_size == kTxtRecordSizeAuto) {
    txt_record_size = GetParam().txt_record.size();
  }

  MdnsEntrySetHost(mdns_entry.get(), "DESKTOP-IAKQS71.local.:4769");
  MdnsEntrySetPort(mdns_entry.get(), 4769);
  const EebusError ret = MdnsEntryParseTxtRecord(mdns_entry.get(), txt_record, (uint16_t)txt_record_size);

  // Assert: Verify with expected return value and txt record fields values
  EXPECT_EQ(GetParam().ret, ret);
  EXPECT_EQ(GetParam().txtvers, StringPtr(MdnsEntryGetTxtVers(mdns_entry.get())));
  EXPECT_EQ(GetParam().id, StringPtr(MdnsEntryGetId(mdns_entry.get())));
  EXPECT_EQ(GetParam().path, StringPtr(MdnsEntryGetPath(mdns_entry.get())));
  EXPECT_EQ(GetParam().ski, StringPtr(MdnsEntryGetSki(mdns_entry.get())));
  EXPECT_EQ(GetParam().reg, StringPtr(MdnsEntryGetRegister(mdns_entry.get())));
  EXPECT_EQ(GetParam().brand, StringPtr(MdnsEntryGetBrand(mdns_entry.get())));
  EXPECT_EQ(GetParam().type, StringPtr(MdnsEntryGetType(mdns_entry.get())));
  EXPECT_EQ(GetParam().model, StringPtr(MdnsEntryGetModel(mdns_entry.get())));

  mdns_entry.reset();

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

static MdnsEntryPtr MakeEntry(const char* host, int port, const char* path_txt_record) {
  MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
  MdnsEntrySetHost(entry.get(), host);
  MdnsEntrySetPort(entry.get(), port);
  if (path_txt_record != nullptr) {
    MdnsEntryParseTxtRecord(entry.get(), path_txt_record, (uint16_t)strlen(path_txt_record));
  }

  return entry;
}

TEST(MdnsEntryToUriTest, NormalHostPortPath) {
  MdnsEntryPtr entry{MakeEntry("myhost.local", 4769, "\013path=/ship/")};
  UriPtr uri{MdnsEntryToUri(entry.get())};
  EXPECT_STREQ(uri.get(), "wss://myhost.local:4769/ship/");
  uri.reset();
  entry.reset();
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryToUriTest, TrailingDotStripped) {
  MdnsEntryPtr entry{MakeEntry("myhost.local.", 4769, "\013path=/ship/")};
  UriPtr uri{MdnsEntryToUri(entry.get())};
  EXPECT_STREQ(uri.get(), "wss://myhost.local:4769/ship/");
  uri.reset();
  entry.reset();
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryToUriTest, AddressDoesNotReplaceHost) {
  MdnsEntryPtr entry{MakeEntry("myhost.local", 4769, "\013path=/ship/")};
  EXPECT_EQ(MdnsEntrySetAddress(entry.get(), "192.0.2.10"), kEebusErrorOk);
  UriPtr uri{MdnsEntryToUri(entry.get())};
  EXPECT_STREQ(uri.get(), "wss://myhost.local:4769/ship/");
  EXPECT_STREQ(MdnsEntryGetHost(entry.get()), "myhost.local");
  EXPECT_STREQ(MdnsEntryGetAddress(entry.get()), "192.0.2.10");
  uri.reset();
  entry.reset();
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryAddressTest, IsReplacedCopiedAndCleared) {
  MdnsEntryPtr entry{MakeEntry("myhost.local", 4769, nullptr)};
  EXPECT_EQ(MdnsEntryGetAddress(entry.get()), nullptr);

  EXPECT_EQ(MdnsEntrySetAddress(entry.get(), "192.0.2.10"), kEebusErrorOk);
  EXPECT_EQ(MdnsEntrySetAddress(entry.get(), "192.0.2.20"), kEebusErrorOk);
  MdnsEntryPtr copy{MdnsEntryCopy(entry.get()), &MdnsEntryDelete};
  EXPECT_STREQ(MdnsEntryGetAddress(copy.get()), "192.0.2.20");

  EXPECT_EQ(MdnsEntrySetAddress(entry.get(), nullptr), kEebusErrorOk);
  EXPECT_EQ(MdnsEntryGetAddress(entry.get()), nullptr);
  EXPECT_STREQ(MdnsEntryGetAddress(copy.get()), "192.0.2.20");

  copy.reset();
  entry.reset();
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryToUriTest, NullHostReturnsNull) {
  MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
  EXPECT_EQ(MdnsEntryToUri(entry.get()), nullptr);
  entry.reset();
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

INSTANTIATE_TEST_SUITE_P(
    MdnsEntrySetResolveInfoTests,
    MdnsEntrySetResolveInfoTests,
    ::testing::Values(
        MdnsEntrySetResolveInfoTestInput{
            .description     = "Test txt buffer overrun"sv,
            .txt_record      = "\012txtvers=1",
            .txt_record_size = 012,
            .ret             = kEebusErrorParse,
            .txtvers         = nullptr,
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test txt buffer underrun"sv,
            .txt_record  = "\011txtvers=10",
            .ret         = kEebusErrorParse,
            .txtvers     = "1",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test no key"sv,
            .txt_record  = "\004=111",
            .ret         = kEebusErrorParse,
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test no value"sv,
            .txt_record  = "\010txtvers=",
            .ret         = kEebusErrorParse,
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test LpcControllableSystem txt record"sv,
            .txt_record  = "\011txtvers=1"
                           "\042id=LpcControllableSystem-001-A0001"
                           "\013path=/ship/"
                           "\054ski=4144df31913b5147324175e64c3c688908a5f3c3"
                           "\016register=false",
            .txtvers     = "1",
            .id          = "LpcControllableSystem-001-A0001",
            .path        = "/ship/",
            .ski         = "4144df31913b5147324175e64c3c688908a5f3c3",
            .reg         = "false",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test enjoyelec txt record"sv,
            .txt_record  = "\011txtvers=1"
                           "\013path=/ship/"
                           "\021id=Enjoyelec_HEMS"
                           "\054ski=47c21b636fa1d15631c5c424b6378b9dcf4cbf7d"
                           "\017brand=enjoyelec"
                           "\012model=HEMS"
                           "\033type=EnergyManagementSystem"
                           "\016register=false",
            .txtvers     = "1",
            .id          = "Enjoyelec_HEMS",
            .path        = "/ship/",
            .ski         = "47c21b636fa1d15631c5c424b6378b9dcf4cbf7d",
            .reg         = "false",
            .brand       = "enjoyelec",
            .type        = "EnergyManagementSystem",
            .model       = "HEMS",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test Swistec txt record"sv,
            .txt_record  = "\011txtvers=1"
                           "\054ski=8ce6d8719688b9c59246dfd7b7579aac9c519cad"
                           "\021id=DSWIC022060001"
                           "\013path=/ship/"
                           "\016register=false"
                           "\015model=SwisBox"
                           "\017type=ControlBox"
                           "\015brand=Swistec",
            .txtvers     = "1",
            .id          = "DSWIC022060001",
            .path        = "/ship/",
            .ski         = "8ce6d8719688b9c59246dfd7b7579aac9c519cad",
            .reg         = "false",
            .brand       = "Swistec",
            .type        = "ControlBox",
            .model       = "SwisBox",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test Ecoflow txt record"sv,
            .txt_record  = "\016register=false"
                           "\024type=ChargingStation"
                           "\020model=PowerPulse"
                           "\015brand=Ecoflow"
                           "\054ski=9fadfb6bdd5b607810e90b596e16165cd21d1e92"
                           "\032id=Ecoflow-PowerPulse-demo"
                           "\013path=/ship/"
                           "\011txtvers=1",
            .txtvers     = "1",
            .id          = "Ecoflow-PowerPulse-demo",
            .path        = "/ship/",
            .ski         = "9fadfb6bdd5b607810e90b596e16165cd21d1e92",
            .reg         = "false",
            .brand       = "Ecoflow",
            .type        = "ChargingStation",
            .model       = "PowerPulse",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test Schneider Electric txt record"sv,
            .txt_record  = "\011txtvers=1"
                           "\021id=1u0022-i2g-191"
                           "\013path=/ship/"
                           "\054ski=cf581a5b1fba5e00292cc235dcc43614891fd48b"
                           "\016register=false"
                           "\017model=HEMSlogic"
                           "\011type=HEMS"
                           "\030brand=Schneider Electric",
            .txtvers     = "1",
            .id          = "1u0022-i2g-191",
            .path        = "/ship/",
            .ski         = "cf581a5b1fba5e00292cc235dcc43614891fd48b",
            .reg         = "false",
            .brand       = "Schneider Electric",
            .type        = "HEMS",
            .model       = "HEMSlogic",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test PPC txt record"sv,
            .txt_record  = "\027model=Steuereinrichtung"
                           "\011type=GCPH"
                           "\011brand=PPC"
                           "\054ski=a1fea7752748d3f8a4b696f1957224b7c5a5f530"
                           "\016register=false"
                           "\013path=/ship/"
                           "\055id=i:32266_u:002518F14BAF_r:Steuereinrichtung"
                           "\011txtvers=1",
            .txtvers     = "1",
            .id          = "i:32266_u:002518F14BAF_r:Steuereinrichtung",
            .path        = "/ship/",
            .ski         = "a1fea7752748d3f8a4b696f1957224b7c5a5f530",
            .reg         = "false",
            .brand       = "PPC",
            .type        = "GCPH",
            .model       = "Steuereinrichtung",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test MENNEKES txt record"sv,
            .txt_record  = "\014model=AMEDIO"
                           "\011type=EVSE"
                           "\016brand=MENNEKES"
                           "\054ski=5f582502a2b9f4333c2258ef0c9e3940d7ae6b50"
                           "\016register=false"
                           "\013path=/ship/"
                           "\027id=AMEDIO_1349201_08794"
                           "\011txtvers=1",
            .txtvers     = "1",
            .id          = "AMEDIO_1349201_08794",
            .path        = "/ship/",
            .ski         = "5f582502a2b9f4333c2258ef0c9e3940d7ae6b50",
            .reg         = "false",
            .brand       = "MENNEKES",
            .type        = "EVSE",
            .model       = "AMEDIO",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test test_eebus_brand txt record"sv,
            .txt_record  = "\030model=test_eebus_gateway"
                           "\027type=test_eebus_Gateway"
                           "\026brand=test_eebus_brand"
                           "\054ski=b5411c134aff8a64ea20621ddfa8eb37cb66c500"
                           "\016register=false"
                           "\013path=/ship/"
                           "\020id=test_eebus_ID"
                           "\011txtvers=1"
                           "\021server_port=39220",
            .txtvers     = "1",
            .id          = "test_eebus_ID",
            .path        = "/ship/",
            .ski         = "b5411c134aff8a64ea20621ddfa8eb37cb66c500",
            .reg         = "false",
            .brand       = "test_eebus_brand",
            .type        = "test_eebus_Gateway",
            .model       = "test_eebus_gateway",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test Elli txt record"sv,
            .txt_record  = "\015model=Wallbox"
                           "\014type=Wallbox"
                           "\012brand=Elli"
                           "\054ski=0a88ab0d65f2b0116cadbdf1cf955512d4795b52"
                           "\016register=false"
                           "\013path=/ship/"
                           "\032id=Elli-Wallbox-2137A1MKNZ"
                           "\011txtvers=1"
                           "\047org.freedesktop.Avahi.cookie=4053815733",
            .txtvers     = "1",
            .id          = "Elli-Wallbox-2137A1MKNZ",
            .path        = "/ship/",
            .ski         = "0a88ab0d65f2b0116cadbdf1cf955512d4795b52",
            .reg         = "false",
            .brand       = "Elli",
            .type        = "Wallbox",
            .model       = "Wallbox",
        },
        MdnsEntrySetResolveInfoTestInput{
            .description = "Test Elli txt record"sv,
            .txt_record  = "\011type=GCPH"
                           "\054ski=efb02aecb789f309f5169f99ac7b9487e04a1d9b"
                           "\006serial"
                           "\016register=false"
                           "\013path=/ship/"
                           "\027model=Steuereinrichtung"
                           "\057id=i:32266_u:EPPCC001161955_r:Steuereinrichtung"
                           "\005cat=1"
                           "\011brand=PPC"
                           "\011txtvers=1",
            .txtvers     = "1",
            .id          = "i:32266_u:EPPCC001161955_r:Steuereinrichtung",
            .path        = "/ship/",
            .ski         = "efb02aecb789f309f5169f99ac7b9487e04a1d9b",
            .reg         = "false",
            .brand       = "PPC",
            .type        = "GCPH",
            .model       = "Steuereinrichtung",
        }
    )
);

TEST(MdnsEntrySetHostTest, RepeatedUpdatesReplaceTheHostWithoutLeaking) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    EXPECT_EQ(MdnsEntrySetHost(entry.get(), "host-a.local"), kEebusErrorOk);
    EXPECT_STREQ(entry->host, "host-a.local");

    // updated again within a browse cycle, as the lwIP mDNS client does for an entry it already tracks
    EXPECT_EQ(MdnsEntrySetHost(entry.get(), "192.168.0.40"), kEebusErrorOk);
    EXPECT_STREQ(entry->host, "192.168.0.40");

    // setting the value it already has (the argument may point at the current host)
    EXPECT_EQ(MdnsEntrySetHost(entry.get(), entry->host), kEebusErrorOk);
    EXPECT_STREQ(entry->host, "192.168.0.40");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntrySetHostTest, NullHostFailsAndKeepsTheCurrentOne) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(MdnsEntrySetHost(entry.get(), "host-a.local"), kEebusErrorOk);

    EXPECT_EQ(MdnsEntrySetHost(entry.get(), nullptr), kEebusErrorMemoryAllocate);
    EXPECT_STREQ(entry->host, "host-a.local");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

// Builds a txt record from "key=value" strings, each one preceded by its length
static std::string MakeTxtRecord(std::initializer_list<std::string_view> records) {
  std::string txt;
  for (const std::string_view record : records) {
    txt.push_back(static_cast<char>(record.size()));
    txt.append(record);
  }

  return txt;
}

TEST(MdnsEntryParseTxtRecordTest, RepeatedKeyKeepsTheFirstValueWithoutLeaking) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    const std::string txt = MakeTxtRecord({"id=first", "id=second", "id=third", "path=/ship/", "path=/other/"});
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), txt.data(), (uint16_t)txt.size()), kEebusErrorOk);

    EXPECT_STREQ(MdnsEntryGetId(entry.get()), "first");
    EXPECT_STREQ(MdnsEntryGetPath(entry.get()), "/ship/");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryParseTxtRecordTest, ManyRepeatedKeysDoNotLeak) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    // a record of 100 entries of 4 bytes each fits into the 16 bit size of a txt record
    std::string txt;
    for (int i = 0; i < 100; ++i) {
      txt += MakeTxtRecord({"id=x"});
    }

    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), txt.data(), (uint16_t)txt.size()), kEebusErrorOk);
    EXPECT_STREQ(MdnsEntryGetId(entry.get()), "x");

    // only the value of the entry is alive besides the entry itself
    const size_t live_with_one_id = heap_used_table.size();
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), txt.data(), (uint16_t)txt.size()), kEebusErrorOk);
    EXPECT_EQ(heap_used_table.size(), live_with_one_id);
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryParseTxtRecordTest, PrefixOfKnownKeyIsNotAccepted) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    // "i", "p", "s", "t", "r", "b", "m" and "ty" are only the beginning of a known key
    const std::string txt = MakeTxtRecord({"i=x", "p=x", "s=x", "t=x", "r=x", "b=x", "m=x", "ty=x", "txtver=x"});
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), txt.data(), (uint16_t)txt.size()), kEebusErrorOk);

    EXPECT_EQ(MdnsEntryGetTxtVers(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetId(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetPath(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetSki(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetRegister(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetBrand(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetType(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetModel(entry.get()), nullptr);
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryParseTxtRecordTest, ExactKeysAreStillAccepted) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    const std::string txt = MakeTxtRecord({"txtvers=1", "id=a", "type=GCPH", "register=true"});
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), txt.data(), (uint16_t)txt.size()), kEebusErrorOk);

    EXPECT_STREQ(MdnsEntryGetTxtVers(entry.get()), "1");
    EXPECT_STREQ(MdnsEntryGetId(entry.get()), "a");
    EXPECT_STREQ(MdnsEntryGetType(entry.get()), "GCPH");
    EXPECT_STREQ(MdnsEntryGetRegister(entry.get()), "true");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryParseTxtRecordTest, NewRecordReplacesTheValuesOfAnEntryWithoutLeaking) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    const std::string first = MakeTxtRecord({"ski=aaaa", "path=/ship/"});
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), first.data(), (uint16_t)first.size()), kEebusErrorOk);
    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "aaaa");

    // the same entry is resolved again with changed values, as a browse client does for an entry it tracks
    const std::string second = MakeTxtRecord({"ski=bbbb", "path=/ship/"});
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), second.data(), (uint16_t)second.size()), kEebusErrorOk);
    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "bbbb");
    EXPECT_STREQ(MdnsEntryGetPath(entry.get()), "/ship/");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryParseTxtRecordTest, AllocationFailureIsReportedAndLeavesNothingBehind) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    const std::string txt = MakeTxtRecord({"id=a", "ski=bbbb"});

    AllocatorFailAfter(0);
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), txt.data(), (uint16_t)txt.size()), kEebusErrorMemoryAllocate);
    AllocatorFailAfter(-1);

    EXPECT_EQ(MdnsEntryGetId(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetSki(entry.get()), nullptr);
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryParseTxtRecordTest, UnsupportedKeysAreSkippedWithoutFailingTheParse) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    const std::string txt = MakeTxtRecord({"unknown=x", "id=a", "s=x", "ski=bbbb"});
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), txt.data(), (uint16_t)txt.size()), kEebusErrorOk);

    EXPECT_STREQ(MdnsEntryGetId(entry.get()), "a");
    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "bbbb");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryParseTxtRecordTest, EmptyKeyOrValueIsReportedButLaterItemsAreStillCollected) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    // The same record through the backends that call MdnsEntryTxtRecordAdd() per item gives ski=good as well
    const std::string txt = MakeTxtRecord({"ski=", "=x", "ski=good", "id=a"});
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), txt.data(), (uint16_t)txt.size()), kEebusErrorParse);

    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "good");
    EXPECT_STREQ(MdnsEntryGetId(entry.get()), "a");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryTxtRecordTest, ValuesAreStoredOnlyOnCommit) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    MdnsEntryTxtRecordState state = {0};
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "aaaa", 4), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "id", 2, "x", 1), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryGetSki(entry.get()), nullptr);
    EXPECT_EQ(MdnsEntryGetId(entry.get()), nullptr);

    MdnsEntryTxtRecordCommit(entry.get(), &state);
    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "aaaa");
    EXPECT_STREQ(MdnsEntryGetId(entry.get()), "x");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryTxtRecordTest, FirstOccurrenceOfAKeyWins) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    // the items of one record, added one by one as the Avahi and FreeRTOS backends do
    MdnsEntryTxtRecordState state = {0};
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "aaaa", 4), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "bbbb", 4), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "id", 2, "x", 1), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "cccc", 4), kEebusErrorOk);
    MdnsEntryTxtRecordCommit(entry.get(), &state);

    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "aaaa");
    EXPECT_STREQ(MdnsEntryGetId(entry.get()), "x");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryTxtRecordTest, CommitReplacesTheValuesOfAnEntryWithoutLeaking) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    MdnsEntryTxtRecordState first_record = {0};
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&first_record, "ski", 3, "aaaa", 4), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&first_record, "id", 2, "x", 1), kEebusErrorOk);
    MdnsEntryTxtRecordCommit(entry.get(), &first_record);

    // the same entry is filled again from another record, which does not have the id
    MdnsEntryTxtRecordState second_record = {0};
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&second_record, "ski", 3, "bbbb", 4), kEebusErrorOk);
    MdnsEntryTxtRecordCommit(entry.get(), &second_record);

    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "bbbb");
    EXPECT_STREQ(MdnsEntryGetId(entry.get()), "x");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryTxtRecordTest, DiscardLeavesTheEntryAsItWas) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    MdnsEntryTxtRecordState first_record = {0};
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&first_record, "ski", 3, "aaaa", 4), kEebusErrorOk);
    MdnsEntryTxtRecordCommit(entry.get(), &first_record);

    MdnsEntryTxtRecordState second_record = {0};
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&second_record, "ski", 3, "bbbb", 4), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&second_record, "id", 2, "x", 1), kEebusErrorOk);
    MdnsEntryTxtRecordDiscard(&second_record);

    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "aaaa");
    EXPECT_EQ(MdnsEntryGetId(entry.get()), nullptr);
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryTxtRecordTest, UnsupportedAndPrefixKeysAreRejected) {
  {
    MdnsEntryTxtRecordState state = {0};
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "unknown", 7, "x", 1), kEebusErrorParse);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "s", 1, "x", 1), kEebusErrorParse);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, nullptr, 0, "x", 1), kEebusErrorParse);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(nullptr, "ski", 3, "x", 1), kEebusErrorInputArgumentNull);
    EXPECT_EQ(state.seen_keys, 0u);
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryTxtRecordTest, FailedAttemptDoesNotHideALaterOccurrenceOfTheKey) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    MdnsEntryTxtRecordState state = {0};

    AllocatorFailAfter(0);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "aaaa", 4), kEebusErrorMemoryAllocate);
    AllocatorFailAfter(-1);

    // The first occurrence was not collected, so the next one is the first one that is taken
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "bbbb", 4), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "cccc", 4), kEebusErrorOk);
    MdnsEntryTxtRecordCommit(entry.get(), &state);

    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "bbbb");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryTxtRecordTest, EmptyValueDoesNotHideALaterOccurrenceOfTheKey) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    MdnsEntryTxtRecordState state = {0};

    // The first occurrences have no usable value, so nothing is collected and the key is not taken
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "", 0), kEebusErrorParse);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, nullptr, 4), kEebusErrorParse);

    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "aaaa", 4), kEebusErrorOk);
    EXPECT_EQ(MdnsEntryTxtRecordAdd(&state, "ski", 3, "bbbb", 4), kEebusErrorOk);
    MdnsEntryTxtRecordCommit(entry.get(), &state);

    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "aaaa");
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST(MdnsEntryParseTxtRecordTest, FailedRecordLeavesTheValuesTheEntryHadUntouched) {
  {
    MdnsEntryPtr entry{MdnsEntryCreate("name", ".local", 0), &MdnsEntryDelete};
    ASSERT_NE(entry, nullptr);

    const std::string first = MakeTxtRecord({"ski=aaaa", "path=/ship/"});
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), first.data(), (uint16_t)first.size()), kEebusErrorOk);

    // the second item of the record cannot be copied: neither the ski nor the id of the record is taken
    const std::string second = MakeTxtRecord({"ski=bbbb", "id=x"});
    AllocatorFailAfter(1);
    EXPECT_EQ(MdnsEntryParseTxtRecord(entry.get(), second.data(), (uint16_t)second.size()), kEebusErrorMemoryAllocate);
    AllocatorFailAfter(-1);

    EXPECT_STREQ(MdnsEntryGetSki(entry.get()), "aaaa");
    EXPECT_STREQ(MdnsEntryGetPath(entry.get()), "/ship/");
    EXPECT_EQ(MdnsEntryGetId(entry.get()), nullptr);
  }

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}
