/*
 * Copyright 2026 NIBE AB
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
 * @brief Unit tests of the Avahi backend: what it makes of the events of the service browser and of the service
 *        resolvers. The functions of avahi-client are replaced by the stubs below, no Avahi daemon is needed
 */

#include "src/ship/mdns/ship_mdns.h"

#include <avahi-client/client.h>
#include <avahi-client/lookup.h>
#include <avahi-client/publish.h>
#include <avahi-common/address.h>
#include <avahi-common/error.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <list>
#include <semaphore>
#include <string>
#include <vector>

#include "src/common/eebus_device_info.h"
#include "src/common/vector.h"
#include "src/ship/api/mdns_entry.h"
#include "tests/unit_tests/memory_leak.inc"

using ::testing::ElementsAre;
using ::testing::IsEmpty;

struct AvahiServiceResolver {
  AvahiIfIndex interface;
  AvahiProtocol protocol;
  std::string name;
  AvahiProtocol address_protocol;
  AvahiServiceResolverCallback callback;
  void* userdata;
};

namespace {

// Stands for the Avahi client library and the daemon. The events are given by the tests while the thread of the
// backend waits for some, so nothing runs concurrently
struct AvahiStub {
  AvahiClientCallback client_callback          = nullptr;
  void* client_userdata                        = nullptr;
  AvahiServiceBrowserCallback browser_callback = nullptr;
  void* browser_userdata                       = nullptr;
  int num_browsers                             = 0;
  int num_resolvers_created                    = 0;
  bool is_resolver_limit_reached               = false;
  std::list<AvahiServiceResolver> resolvers;
  std::binary_semaphore is_browsing{0};
};

AvahiStub* avahi = nullptr;

// Handles that are never dereferenced
template <typename T>
T* Dummy() {
  static char handle;
  return reinterpret_cast<T*>(&handle);
}

}  // namespace

AvahiClient* avahi_client_new(const AvahiPoll*, AvahiClientFlags, AvahiClientCallback callback, void* userdata, int*) {
  avahi->client_callback = callback;
  avahi->client_userdata = userdata;
  callback(Dummy<AvahiClient>(), AVAHI_CLIENT_S_RUNNING, userdata);
  avahi->is_browsing.release();
  return Dummy<AvahiClient>();
}

void avahi_client_free(AvahiClient*) {}

int avahi_client_errno(AvahiClient*) {
  return AVAHI_ERR_TIMEOUT;
}

AvahiClientState avahi_client_get_state(AvahiClient*) {
  return AVAHI_CLIENT_S_RUNNING;
}

const char* avahi_client_get_host_name_fqdn(AvahiClient*) {
  return "hems.local";
}

AvahiServiceBrowser* avahi_service_browser_new(
    AvahiClient*,
    AvahiIfIndex,
    AvahiProtocol,
    const char*,
    const char*,
    AvahiLookupFlags,
    AvahiServiceBrowserCallback callback,
    void* userdata
) {
  avahi->browser_callback = callback;
  avahi->browser_userdata = userdata;
  ++avahi->num_browsers;
  return Dummy<AvahiServiceBrowser>();
}

int avahi_service_browser_free(AvahiServiceBrowser*) {
  --avahi->num_browsers;
  return AVAHI_OK;
}

AvahiServiceResolver* avahi_service_resolver_new(
    AvahiClient*,
    AvahiIfIndex interface,
    AvahiProtocol protocol,
    const char* name,
    const char*,
    const char*,
    AvahiProtocol address_protocol,
    AvahiLookupFlags,
    AvahiServiceResolverCallback callback,
    void* userdata
) {
  if (avahi->is_resolver_limit_reached) {
    return nullptr;
  }

  ++avahi->num_resolvers_created;
  avahi->resolvers.push_back({interface, protocol, name, address_protocol, callback, userdata});
  return &avahi->resolvers.back();
}

int avahi_service_resolver_free(AvahiServiceResolver* resolver) {
  avahi->resolvers.remove_if([resolver](const AvahiServiceResolver& r) { return &r == resolver; });
  return AVAHI_OK;
}

AvahiRecordBrowser*
avahi_record_browser_new(AvahiClient*, AvahiIfIndex, AvahiProtocol, const char*, uint16_t, uint16_t, AvahiLookupFlags, AvahiRecordBrowserCallback, void*) {
  return nullptr;
}

int avahi_record_browser_free(AvahiRecordBrowser*) {
  return AVAHI_OK;
}

AvahiEntryGroup* avahi_entry_group_new(AvahiClient*, AvahiEntryGroupCallback, void*) {
  return Dummy<AvahiEntryGroup>();
}

int avahi_entry_group_free(AvahiEntryGroup*) {
  return AVAHI_OK;
}

int avahi_entry_group_commit(AvahiEntryGroup*) {
  return AVAHI_OK;
}

int avahi_entry_group_reset(AvahiEntryGroup*) {
  return AVAHI_OK;
}

int avahi_entry_group_is_empty(AvahiEntryGroup*) {
  return 1;
}

int avahi_entry_group_add_service_strlst(AvahiEntryGroup*, AvahiIfIndex, AvahiProtocol, AvahiPublishFlags, const char*, const char*, const char*, const char*, uint16_t, AvahiStringList*) {
  return AVAHI_OK;
}

int avahi_entry_group_add_record(
    AvahiEntryGroup*,
    AvahiIfIndex,
    AvahiProtocol,
    AvahiPublishFlags,
    const char*,
    uint16_t,
    uint16_t,
    uint32_t,
    const void*,
    size_t
) {
  return AVAHI_OK;
}

namespace {

constexpr AvahiIfIndex kEth0     = 2;
constexpr AvahiIfIndex kWlan0    = 3;
constexpr const char* kLocalSki  = "1bb991d59a94cc1925486be3addb07200b9d7680";
constexpr const char* kRemoteSki = "40c61c3526f271e8e1547851c46f6ea20d4c6f83";
constexpr const char* kName      = "heat-pump";
constexpr const char* kHost      = "heat-pump.local";

struct FoundEntry {
  std::string ski;
  std::string host;
  std::string address;  // "-" if there is none
  uint16_t port;

  bool operator==(const FoundEntry&) const = default;
};

std::ostream& operator<<(std::ostream& os, const FoundEntry& entry) {
  return os << entry.ski << " " << entry.host << " " << entry.address << ":" << entry.port;
}

FoundEntry RemoteEntry(const char* address, uint16_t port = 4712) {
  return {kRemoteSki, kHost, address, port};
}

class ShipMdnsAvahiTests : public ::testing::Test {
 protected:
  void SetUp() override {
    avahi = &stub_;

    EebusDeviceInfo* const info = EebusDeviceInfoCreate("HEMS", "Vendor", "Brand", "Model", "123", "ship-id");
    mdns_                       = ShipMdnsCreate(kLocalSki, info, "hems", 4710, OnEntriesFound, this);
    EebusDeviceInfoDelete(info);
    ASSERT_NE(mdns_, nullptr);
    ASSERT_EQ(SHIP_MDNS_START(mdns_), kEebusErrorOk);
    stub_.is_browsing.acquire();
  }

  void TearDown() override {
    MdnsDelete(mdns_);
    EXPECT_TRUE(stub_.resolvers.empty());
    EXPECT_EQ(stub_.num_browsers, 0);
    EXPECT_EQ(AllocatorLiveCount(), 0u);
    avahi = nullptr;
  }

  static void OnEntriesFound(Vector* entries, void* ctx) {
    auto* const self = static_cast<ShipMdnsAvahiTests*>(ctx);

    self->found_.clear();
    for (size_t i = 0; i < VectorGetSize(entries); ++i) {
      const auto* const entry   = static_cast<const MdnsEntry*>(VectorGetElement(entries, i));
      const char* const address = MdnsEntryGetAddress(entry);
      self->found_.push_back({
          MdnsEntryGetSki(entry),
          MdnsEntryGetHost(entry),
          (address != nullptr) ? address : "-",
          MdnsEntryGetPort(entry),
      });
    }

    ++self->num_reports_;
    VectorFreeElements(entries);
    VectorDestruct(entries);
    EEBUS_FREE(entries);
  }

  void Browser(AvahiBrowserEvent event, AvahiIfIndex interface, AvahiProtocol protocol) {
    stub_.browser_callback(
        Dummy<AvahiServiceBrowser>(),
        interface,
        protocol,
        event,
        kName,
        "_ship._tcp",
        "local",
        static_cast<AvahiLookupResultFlags>(0),
        stub_.browser_userdata
    );
  }

  // The open resolver of the instance on the interface and protocol, nullptr if there is none
  AvahiServiceResolver* Resolver(AvahiIfIndex interface, AvahiProtocol protocol) {
    for (AvahiServiceResolver& r : stub_.resolvers) {
      if ((r.interface == interface) && (r.protocol == protocol)) {
        return &r;
      }
    }
    return nullptr;
  }

  void Found(AvahiServiceResolver* r, const char* address_str, uint16_t port = 4712, const char* ski = kRemoteSki) {
    ASSERT_NE(r, nullptr);
    AvahiAddress address;
    ASSERT_NE(avahi_address_parse(address_str, AVAHI_PROTO_UNSPEC, &address), nullptr);

    AvahiStringList* txt = nullptr;
    txt                  = avahi_string_list_add_pair(txt, "txtvers", "1");
    txt                  = avahi_string_list_add_pair(txt, "id", "remote-id");
    txt                  = avahi_string_list_add_pair(txt, "path", "/ship/");
    txt                  = avahi_string_list_add_pair(txt, "ski", ski);
    txt                  = avahi_string_list_add_pair(txt, "register", "false");
    Resolved(r, AVAHI_RESOLVER_FOUND, kHost, &address, port, txt);
    avahi_string_list_free(txt);
  }

  void Failure(AvahiServiceResolver* r) {
    ASSERT_NE(r, nullptr);
    Resolved(r, AVAHI_RESOLVER_FAILURE, nullptr, nullptr, 0, nullptr);
  }

  static void Resolved(
      AvahiServiceResolver* r,
      AvahiResolverEvent event,
      const char* host,
      const AvahiAddress* address,
      uint16_t port,
      AvahiStringList* txt
  ) {
    r->callback(
        r,
        r->interface,
        r->protocol,
        event,
        r->name.c_str(),
        "_ship._tcp",
        "local",
        host,
        address,
        port,
        txt,
        static_cast<AvahiLookupResultFlags>(0),
        r->userdata
    );
  }

  AvahiStub stub_;
  ShipMdnsObject* mdns_ = nullptr;
  std::vector<FoundEntry> found_;
  int num_reports_ = 0;
};

TEST_F(ShipMdnsAvahiTests, ReportsHostNameAndAddress) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  EXPECT_EQ(num_reports_, 0);

  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10");
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("192.0.2.10")));
}

TEST_F(ShipMdnsAvahiTests, ReportsOnlyHostNameForIpv6Address) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET6);
  Found(Resolver(kEth0, AVAHI_PROTO_INET6), "fe80::1");
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("-")));
}

// The host gets another address, the service itself stays: the browser has nothing to report
TEST_F(ShipMdnsAvahiTests, ReportsNewAddressWithoutRemovalOfService) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10");
  EXPECT_EQ(stub_.num_resolvers_created, 1);

  // The change is resolved again
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.20", 4713);
  EXPECT_EQ(stub_.num_resolvers_created, 2);
  EXPECT_EQ(stub_.resolvers.size(), 1u);
  EXPECT_EQ(num_reports_, 1);

  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.20", 4713);
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("192.0.2.20", 4713)));
  EXPECT_EQ(stub_.num_resolvers_created, 2);
}

// Avahi reports the address from before the outage when the host is back, see MdnsResolverCallback()
TEST_F(ShipMdnsAvahiTests, DoesNotTakeAddressOfResolverThatFoundTheServiceBefore) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10");
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10");
  EXPECT_EQ(num_reports_, 1);

  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.20");
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("192.0.2.20")));
}

TEST_F(ShipMdnsAvahiTests, TakesChangeIfNoNewResolverCanBeCreated) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10");

  stub_.is_resolver_limit_reached = true;
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.20");
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("192.0.2.20")));
  EXPECT_EQ(stub_.resolvers.size(), 1u);
}

TEST_F(ShipMdnsAvahiTests, FallsBackToHostNameWhileThereIsNoAddress) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  Failure(Resolver(kEth0, AVAHI_PROTO_INET));
  EXPECT_EQ(num_reports_, 0);
  EXPECT_EQ(stub_.num_resolvers_created, 1);

  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10");
  Failure(Resolver(kEth0, AVAHI_PROTO_INET));
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("-")));
  EXPECT_EQ(stub_.num_resolvers_created, 2);

  // The new resolver finds nothing either, it is kept
  Failure(Resolver(kEth0, AVAHI_PROTO_INET));
  EXPECT_EQ(stub_.num_resolvers_created, 2);
  EXPECT_EQ(num_reports_, 2);

  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.20");
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("192.0.2.20")));
}

// With any other address family the replacement of an IPv4 address may be an IPv6 one
TEST_F(ShipMdnsAvahiTests, ResolvesAddressOfTheProtocolTheServiceWasFoundWith) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET6);
  ASSERT_EQ(stub_.resolvers.size(), 2u);
  EXPECT_EQ(Resolver(kEth0, AVAHI_PROTO_INET)->address_protocol, AVAHI_PROTO_INET);
  EXPECT_EQ(Resolver(kEth0, AVAHI_PROTO_INET6)->address_protocol, AVAHI_PROTO_INET6);
}

TEST_F(ShipMdnsAvahiTests, ReportsServiceOnceAndPrefersEntryWithAddress) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET6);
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  Browser(AVAHI_BROWSER_NEW, kWlan0, AVAHI_PROTO_INET);
  Found(Resolver(kEth0, AVAHI_PROTO_INET6), "fe80::1");
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10");
  Found(Resolver(kWlan0, AVAHI_PROTO_INET), "198.51.100.10");
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("192.0.2.10")));

  // What is left is used when the service is gone on one of the interfaces
  Browser(AVAHI_BROWSER_REMOVE, kEth0, AVAHI_PROTO_INET);
  EXPECT_EQ(Resolver(kEth0, AVAHI_PROTO_INET), nullptr);
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("198.51.100.10")));

  Browser(AVAHI_BROWSER_REMOVE, kWlan0, AVAHI_PROTO_INET);
  EXPECT_THAT(found_, ElementsAre(RemoteEntry("-")));

  Browser(AVAHI_BROWSER_REMOVE, kEth0, AVAHI_PROTO_INET6);
  EXPECT_THAT(found_, IsEmpty());
  EXPECT_TRUE(stub_.resolvers.empty());
}

TEST_F(ShipMdnsAvahiTests, DoesNotReportOwnService) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10", 4710, kLocalSki);
  Browser(AVAHI_BROWSER_REMOVE, kEth0, AVAHI_PROTO_INET);
  EXPECT_EQ(num_reports_, 0);
}

TEST_F(ShipMdnsAvahiTests, KeepsBrowserWhenHostNameChanges) {
  Browser(AVAHI_BROWSER_NEW, kEth0, AVAHI_PROTO_INET);
  Found(Resolver(kEth0, AVAHI_PROTO_INET), "192.0.2.10");

  stub_.client_callback(Dummy<AvahiClient>(), AVAHI_CLIENT_S_REGISTERING, stub_.client_userdata);
  stub_.client_callback(Dummy<AvahiClient>(), AVAHI_CLIENT_S_RUNNING, stub_.client_userdata);
  EXPECT_EQ(stub_.num_browsers, 1);
  EXPECT_EQ(stub_.resolvers.size(), 1u);
}

}  // namespace
