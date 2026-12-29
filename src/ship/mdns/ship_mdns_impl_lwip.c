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
 * @brief LwIP implementation of the SHIP mDNS platform part (see ship_mdns_impl.h) for FreeRTOS (AT91SAM9261 and
 *        similar targets).
 *
 * Service announcement uses the LwIP mDNS responder (mdns_resp API).
 * Service browsing sends raw PTR queries over multicast UDP, receives
 * responses via a BSD socket, and parses PTR/SRV/TXT records in one pass.
 *
 * Two things that the responder of lwIP does not do are done here, from the
 * same socket: the goodbye (records with a TTL of zero) of the SHIP service,
 * and the whole announcement of a SHIP Pairing Service request, which is
 * announced, answered and withdrawn without the responder. The TXT record of a
 * request is about 400 bytes, more than the 255 bytes that a service of lwIP
 * holds, so with lwIP it would need a patch of its mdns.c. That way no patch of
 * lwIP is needed. What the request gives up is the probing and the conflict
 * handling of the responder: its instance name is the one of the device, which
 * is unique.
 *
 * The browse socket uses SO_REUSEADDR so it coexists with the PCB that
 * mdns_resp creates internally on port 5353. udp_bind() lets two sockets share
 * a port only if SOF_REUSEADDR is set on BOTH, and some versions of lwIP
 * (2.1.2 for example) do not set it on the PCB of the responder, so Start()
 * sets it (MdnsResponderAllowPortSharing()). LwIP delivers an incoming
 * multicast packet to all PCBs bound to the port only with SO_REUSE_RXTOALL;
 * otherwise the browse socket takes the packets away from the responder.
 *
 * Required lwipopts.h settings:
 *   #define LWIP_MDNS_RESPONDER   1
 *   #define LWIP_IGMP             1
 *   #define LWIP_UDP              1
 *   #define LWIP_SOCKET           1
 *   #define LWIP_SO_REUSE         1   // setsockopt(SO_REUSEADDR) of the browse socket
 *   #define SO_REUSE              1   // udp_bind() accepts a second bind to the port
 *   #define SO_REUSE_RXTOALL      1   // multicast packets reach all PCBs of the port
 *   #define MDNS_MAX_SERVICES     4   // at least 1
 */

#include "lwip/apps/mdns.h"
#include "lwip/igmp.h"
#include "lwip/ip4_addr.h"
#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include "lwip/udp.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "src/common/array_util.h"
#include "src/common/debug.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_device_info.h"
#include "src/common/eebus_mutex/eebus_mutex.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/common/freertos/freertos.h"
#include "src/common/freertos/task.h"
#include "src/common/vector.h"
#include "src/ship/api/mdns_entry.h"
#include "src/ship/api/ship_mdns_interface.h"
#include "src/ship/api/ship_pairing_entry.h"
#include "src/ship/mdns/mdns_debug.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_query.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_question.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_record_iterator.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_response.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_service.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_service_container.h"
#include "src/ship/mdns/ship_mdns_impl.h"

#if MDNS_DEBUG
#define MDNS_DEBUG_PRINTF(fmt, ...) DebugPrintf(fmt, ##__VA_ARGS__)
#else
#define MDNS_DEBUG_PRINTF(fmt, ...)
#endif

static const char* kShipServiceType  = "_ship";
static const char kShipServiceName[] = "_ship._tcp.local";

// The SHIP Pairing Service, section 5. A query needs the whole dotted name
static const char kShipPairingServiceName[] = SHIP_PAIRING_SERVICE_TYPE ".local";

// Largest TXT record of a shippairing request that is announced, in bytes with the length byte of every string. The
// packet that carries it has to stay within one Ethernet frame (1500 bytes, less 20 of IP and 8 of UDP header). Without
// the TXT record, the largest response (63-byte labels) is 496 bytes, which leaves 976. A string is one length byte and
// up to 255 bytes
#define MDNS_PAIRING_TXT_MAX_SIZE 976u
#define MDNS_TXT_STRING_MAX_SIZE 255u

#define MDNS_PORT 5353u
#define MDNS_MCAST_A 224u
#define MDNS_MCAST_B 0u
#define MDNS_MCAST_C 0u
#define MDNS_MCAST_D 251u

/** Stack size of the mDNS browse thread in bytes, can be overridden with a compile definition */
#ifndef EEBUS_MDNS_BROWSE_STACK_SIZE
#define EEBUS_MDNS_BROWSE_STACK_SIZE 8192
#endif

/* Query timeout before giving up waiting for responses */
static const uint32_t kQueryTimeoutMs = 5000u;

/* A receive wait is cut into slices of this length so the browse thread notices
 * a link change (or Stop()) within about this long instead of at the end of a
 * possibly 20 s window. */
static const uint32_t kReceiveSliceMs = 500u;

/* Once every tracked service is complete (PTR+SRV+TXT+address), keep listening
 * this long before ending the window: several responders answer a query with
 * random delays of 20-120 ms, so stopping at the first complete packet could
 * miss the others. */
static const uint32_t kCompleteGraceMs = 300u;

/* How often the browse thread re-checks the link while it is down. */
static const uint32_t kLinkDownPollMs = 250u;

/*
 * DNS record TTLs (RFC 6762 §10): short for the netif's host A/AAAA record,
 * since its IP can change (e.g. DHCP renewal); the long-lived default for
 * the service's PTR/SRV/TXT records, which don't depend on the IP.
 */
static const uint32_t kMdnsHostDnsTtlSeconds    = 120u;
static const uint32_t kMdnsServiceDnsTtlSeconds = 4500u;

// A request is announced twice, one second apart (RFC 6762 section 8.3), and again at the start of every browse cycle
static const uint8_t kPairingAnnounceCount       = 2u;
static const uint32_t kPairingAnnounceIntervalMs = 1000u;

typedef struct MdnsImplLwip MdnsImplLwip;

struct MdnsImplLwip {
  ShipMdnsImplObject obj;

  ShipMdns* owner;
  const ShipMdnsServiceInfo* info;

  struct netif* netif;
  bool is_resp_netif_added;  // mdns_resp_add_netif() succeeded and is not yet removed
  int browse_sock;           // BSD socket, -1 when closed
  bool is_mcast_joined;      // browse socket joined the mDNS multicast group
  s8_t service_slot;         // mdns_resp service slot
  uint8_t conflict_count;    // Name conflicts since Start(), makes each replacement name different

  // The tcpip thread replaces the name after a conflict. The lock is only held to copy it, never while sending, as
  // that thread takes it with the tcpip core lock held
  EebusMutexObject* name_lock;
  char name[MDNS_LABEL_MAXLEN + 1];  // Name of the host and of the SHIP service: the configured one or a replacement

  u32_t cycle_ip4;                   // IPv4 address when the current browse cycle started, see BrowseShouldAbort()
  MdnsDnsServiceContainer services;  // Found by the current browse cycle, only used by the browse thread

  EebusThreadObject* thread;
  bool cancel;

  // SHIP Pairing Service. The request and the state of its announcement belong to pairing_lock: the node announces and
  // withdraws it, the browse thread answers the queries for it and repeats the announcement
  EebusMutexObject* pairing_lock;
  const ShipMdnsPairingService* pairing;     // The announced request, owned by ShipMdns, NULL if none
  uint8_t pairing_announces_left;            // Announcements of the request that are still to be sent
  TickType_t pairing_next_announce_tick;     // The tick at which the next one is due
  MdnsDnsServiceContainer pairing_services;  // Found by the current browse cycle, only used by the browse thread
  volatile bool is_browse_restart_wanted;    // A pairing browse started: do not wait for the end of this cycle
};

#define MDNS_IMPL_LWIP(obj) ((MdnsImplLwip*)(obj))

// The instance that owns the responder, for NameResultCallback(). Only written with the tcpip core lock held.
static MdnsImplLwip* active_mdns = NULL;

static void Destruct(ShipMdnsImplObject* self);
static EebusError Start(ShipMdnsImplObject* self);
static void Stop(ShipMdnsImplObject* self);
static EebusError RegisterService(ShipMdnsImplObject* self);
static void DeregisterService(ShipMdnsImplObject* self);
static EebusError StartPairingBrowse(ShipMdnsImplObject* self);
static void StopPairingBrowse(ShipMdnsImplObject* self);
static EebusError RegisterPairingService(ShipMdnsImplObject* self, const ShipMdnsPairingService* service);
static void DeregisterPairingService(ShipMdnsImplObject* self);

// The announcement of a shippairing request, used by the browse thread before it is defined
static void AnswerPairingQuery(MdnsImplLwip* mdns, const uint8_t* buf, size_t len);
static void PairingAnnounceTick(MdnsImplLwip* mdns);
static void RearmPairingAnnouncement(MdnsImplLwip* mdns);

static const ShipMdnsImplInterface kMdnsImplLwipMethods = {
    .destruct           = Destruct,
    .start              = Start,
    .stop               = Stop,
    .register_service   = RegisterService,
    .deregister_service = DeregisterService,

    .start_pairing_browse       = StartPairingBrowse,
    .stop_pairing_browse        = StopPairingBrowse,
    .register_pairing_service   = RegisterPairingService,
    .deregister_pairing_service = DeregisterPairingService,
};

static void MdnsImplLwipConstruct(MdnsImplLwip* self, ShipMdns* owner) {
  SHIP_MDNS_IMPL_INTERFACE(self) = &kMdnsImplLwipMethods;

  self->owner               = owner;
  self->info                = ShipMdnsGetServiceInfo(owner);
  self->netif               = netif_default;
  self->is_resp_netif_added = false;
  self->is_mcast_joined     = false;
  self->cycle_ip4           = 0;
  self->browse_sock         = -1;
  self->service_slot        = -1;
  self->name_lock           = EebusMutexCreate();
  self->name[0]             = '\0';
  self->thread              = NULL;
  self->cancel              = false;

  MdnsDnsServiceContainerConstruct(&self->services, MDNS_DNS_MAX_SERVICES);

  self->pairing                    = NULL;
  self->pairing_lock               = EebusMutexCreate();
  self->pairing_announces_left     = 0;
  self->pairing_next_announce_tick = 0;

  self->is_browse_restart_wanted = false;

  MdnsDnsServiceContainerConstructForService(
      &self->pairing_services,
      MDNS_DNS_MAX_SERVICES,
      kShipPairingServiceName,
      true
  );
}

ShipMdnsImplObject* ShipMdnsImplCreate(ShipMdns* mdns) {
  MdnsImplLwip* const self = (MdnsImplLwip*)EEBUS_MALLOC(sizeof(MdnsImplLwip));
  if (self == NULL) {
    return NULL;
  }

  MdnsImplLwipConstruct(self, mdns);
  if ((self->pairing_lock == NULL) || (self->name_lock == NULL)) {
    ShipMdnsImplDelete(SHIP_MDNS_IMPL_OBJECT(self));
    return NULL;
  }

  return SHIP_MDNS_IMPL_OBJECT(self);
}

static void Destruct(ShipMdnsImplObject* self) {
  Stop(self);
  MdnsDnsServiceContainerDestruct(&MDNS_IMPL_LWIP(self)->services);
  MdnsDnsServiceContainerDestruct(&MDNS_IMPL_LWIP(self)->pairing_services);
  EebusMutexDelete(MDNS_IMPL_LWIP(self)->pairing_lock);
  MDNS_IMPL_LWIP(self)->pairing_lock = NULL;
  EebusMutexDelete(MDNS_IMPL_LWIP(self)->name_lock);
  MDNS_IMPL_LWIP(self)->name_lock = NULL;
}

static void MdnsAddParsedService(MdnsImplLwip* mdns, const MdnsDnsService* ps) {
  // Prefer the resolved IP as the host: EebusSocketCreateConnection() cannot always resolve a .local name (lwIP needs
  // LWIP_DNS_SUPPORT_MDNS_QUERIES for it), but it accepts an IP string.
  // Without an IP the raw hostname stays, and a client connect fails until a later cycle or an upsert resolves it
  char ip_str[16];
  const char* host = ps->host;
  if (ps->has_ip) {
    snprintf(ip_str, sizeof(ip_str), "%u.%u.%u.%u", ps->ip[0], ps->ip[1], ps->ip[2], ps->ip[3]);
    host = ip_str;
  }

  MdnsEntry* const entry = MdnsEntryCreate(ps->instance_name, "local.", 0);
  if (!entry) {
    return;
  }

  MdnsEntrySetHost(entry, host);
  MdnsEntrySetPort(entry, ps->port);
  MdnsEntryParseTxtRecord(entry, (const char*)ps->txt, ps->txt_len);

  ShipMdnsAddEntry(mdns->owner, entry);
}

// The netif is never NULL here: the browse thread is only started after TryStart() has checked it
static bool LinkIsUp(const MdnsImplLwip* mdns) {
  return netif_is_up(mdns->netif) && netif_is_link_up(mdns->netif);
}

static u32_t NetifIp4(const MdnsImplLwip* mdns) {
  return ip4_addr_get_u32(netif_ip4_addr(mdns->netif));
}

// The browse thread polls the netif instead of using an lwIP callback, which has no user argument. A link that went
// down ends the cycle here, and the loop waits for it to come back. A new IPv4 address means peers may be
// (re)appearing: browse at once
static bool BrowseShouldAbort(const MdnsImplLwip* mdns) {
  return mdns->cancel || mdns->is_browse_restart_wanted || !LinkIsUp(mdns) || (NetifIp4(mdns) != mdns->cycle_ip4);
}

static bool JoinMulticastGroup(MdnsImplLwip* mdns) {
  struct ip_mreq mreq;
  mreq.imr_multiaddr.s_addr = PP_HTONL(LWIP_MAKEU32(MDNS_MCAST_A, MDNS_MCAST_B, MDNS_MCAST_C, MDNS_MCAST_D));
  mreq.imr_interface.s_addr = INADDR_ANY;

  if (lwip_setsockopt(mdns->browse_sock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) {
    MDNS_DEBUG_PRINTF("IP_ADD_MEMBERSHIP failed, will retry\n");
    mdns->is_mcast_joined = false;
    return false;
  }

  mdns->is_mcast_joined = true;
  return true;
}

static EebusError OpenBrowseSocket(MdnsImplLwip* mdns) {
  const int sock = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock < 0) {
    MDNS_DEBUG_PRINTF("socket() failed\n");
    return kEebusErrorInit;
  }

  const int reuse = 1;
  lwip_setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family      = AF_INET;
  addr.sin_port        = lwip_htons(MDNS_PORT);
  addr.sin_addr.s_addr = INADDR_ANY;

  if (lwip_bind(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
    MDNS_DEBUG_PRINTF("bind() failed on port %u\n", MDNS_PORT);
    lwip_close(sock);
    return kEebusErrorInit;
  }

  mdns->browse_sock = sock;

  // A failed join is not fatal: the browse loop retries it and the responder works regardless
  JoinMulticastGroup(mdns);
  return kEebusErrorOk;
}

// Waits for one packet until the tick time wait_until, but never longer than kReceiveSliceMs so that the caller can
// check for an abort. Returns its length, 0 if none arrived (slice timeout, deadline passed or a failed read) or -1 if
// the socket is closed
static ssize_t BrowseSocketReceive(MdnsImplLwip* mdns, TickType_t wait_until, uint8_t* buf, size_t buf_size) {
  // The deadline may have passed since the caller checked it. A receive timeout of 0 would wait forever
  const int32_t remaining_ticks = (int32_t)(wait_until - xTaskGetTickCount());
  if (remaining_ticks <= 0) {
    return 0;
  }

  const uint32_t remaining_ms = (uint32_t)remaining_ticks * portTICK_PERIOD_MS;
  const uint32_t timeout_ms   = (remaining_ms < kReceiveSliceMs) ? remaining_ms : kReceiveSliceMs;

  struct timeval tv;
  tv.tv_sec  = (long)(timeout_ms / 1000u);
  tv.tv_usec = (long)((timeout_ms % 1000u) * 1000u);
  lwip_setsockopt(mdns->browse_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  const ssize_t n = lwip_recv(mdns->browse_sock, buf, buf_size, 0);
  if (n > 0) {
    return n;
  }

  if (mdns->browse_sock < 0) {
    return -1;
  }

  // A failure that returns at once (error) must not turn the caller's loop into a busy loop
  vTaskDelay(pdMS_TO_TICKS(1));
  return 0;
}

// Sends a packet to the mDNS multicast group
static void BrowseSocketSend(MdnsImplLwip* mdns, const uint8_t* buf, size_t len) {
  struct sockaddr_in dst;
  memset(&dst, 0, sizeof(dst));
  dst.sin_family      = AF_INET;
  dst.sin_port        = lwip_htons(MDNS_PORT);
  dst.sin_addr.s_addr = PP_HTONL(LWIP_MAKEU32(MDNS_MCAST_A, MDNS_MCAST_B, MDNS_MCAST_C, MDNS_MCAST_D));

  lwip_sendto(mdns->browse_sock, buf, len, 0, (struct sockaddr*)&dst, sizeof(dst));
}

static void SendPtrQuery(MdnsImplLwip* mdns) {
  const size_t len   = MdnsDnsBuildPtrQuery(NULL, 0);
  uint8_t* const buf = (uint8_t*)EEBUS_MALLOC(len);
  if (buf == NULL) {
    return;
  }

  if (MdnsDnsBuildPtrQuery(buf, len) == len) {
    BrowseSocketSend(mdns, buf, len);
  }

  EEBUS_FREE(buf);
}

static void SendResolveQuery(MdnsImplLwip* mdns, const char* instance_name) {
  const size_t len = MdnsDnsBuildResolveQuery(NULL, 0, instance_name);
  if (len == 0) {
    return;
  }

  uint8_t* const buf = (uint8_t*)EEBUS_MALLOC(len);
  if (buf == NULL) {
    return;
  }

  if (MdnsDnsBuildResolveQuery(buf, len, instance_name) == len) {
    BrowseSocketSend(mdns, buf, len);
  }

  EEBUS_FREE(buf);
}

static void SendHostAddressQuery(MdnsImplLwip* mdns, const char* hostname) {
  const size_t len = MdnsDnsBuildHostAddressQuery(NULL, 0, hostname);
  if (len == 0) {
    return;
  }

  uint8_t* const buf = (uint8_t*)EEBUS_MALLOC(len);
  if (buf == NULL) {
    return;
  }

  if (MdnsDnsBuildHostAddressQuery(buf, len, hostname) == len) {
    BrowseSocketSend(mdns, buf, len);
  }

  EEBUS_FREE(buf);
}

static bool PairingBrowseIsOn(const MdnsImplLwip* mdns) {
  return ShipMdnsIsPairingBrowseOn(mdns->owner);
}

static void SendPairingPtrQuery(MdnsImplLwip* mdns) {
  const size_t len = MdnsDnsBuildPtrQueryForService(NULL, 0, kShipPairingServiceName);

  uint8_t* const buf = (uint8_t*)EEBUS_MALLOC(len);
  if (buf == NULL) {
    return;
  }

  if (MdnsDnsBuildPtrQueryForService(buf, len, kShipPairingServiceName) == len) {
    BrowseSocketSend(mdns, buf, len);
  }

  EEBUS_FREE(buf);
}

static void SendPairingResolveQuery(MdnsImplLwip* mdns, const char* instance_name) {
  const size_t len = MdnsDnsBuildResolveQueryForService(NULL, 0, instance_name, kShipPairingServiceName);
  if (len == 0) {
    return;
  }

  uint8_t* const buf = (uint8_t*)EEBUS_MALLOC(len);
  if (buf == NULL) {
    return;
  }

  if (MdnsDnsBuildResolveQueryForService(buf, len, instance_name, kShipPairingServiceName) == len) {
    BrowseSocketSend(mdns, buf, len);
  }

  EEBUS_FREE(buf);
}

// A cycle is complete when every SHIP instance is. A pairing browse that has found nothing does not hold it up: nobody
// may be asking for pairing at all
static bool BrowseIsComplete(MdnsImplLwip* mdns, bool is_pairing_on) {
  bool is_complete = MdnsDnsServiceContainerIsComplete(&mdns->services);

  if (is_pairing_on && (MdnsDnsServiceContainerGetSize(&mdns->pairing_services) > 0)) {
    is_complete = is_complete && MdnsDnsServiceContainerIsComplete(&mdns->pairing_services);
  }

  return is_complete;
}

// Reports the pairing requests found so far to ShipMdns. A request needs its TXT record to be reported: the host name
// and the port are not used (section 5.3)
static void NotifyPairingEntries(MdnsImplLwip* mdns) {
  ShipMdnsResetPairingEntries(mdns->owner);

  const size_t count = MdnsDnsServiceContainerGetSize(&mdns->pairing_services);
  for (size_t service_idx = 0; service_idx < count; service_idx++) {
    const MdnsDnsService* const service = MdnsDnsServiceContainerGet(&mdns->pairing_services, service_idx);
    if (service->has_txt) {
      ShipMdnsAddPairingEntry(mdns->owner, service->instance_name, (const char*)service->txt, service->txt_len);
    }
  }

  ShipMdnsNotifyPairingEntries(mdns->owner);
}

// Parses one packet into the tracked services and reports what is known of them to ShipMdns
static void ProcessPacket(MdnsImplLwip* mdns, const uint8_t* buf, size_t len, bool is_pairing_on) {
  AnswerPairingQuery(mdns, buf, len);

  MdnsDnsServiceContainerParseResponse(&mdns->services, buf, len);
  if (is_pairing_on) {
    MdnsDnsServiceContainerParseResponse(&mdns->pairing_services, buf, len);
  }

  // Only what a record of this packet changed: a service that repeats what it has costs nothing
  const size_t count = MdnsDnsServiceContainerGetSize(&mdns->services);
  for (size_t service_idx = 0; service_idx < count; service_idx++) {
    MdnsDnsService* const service = MdnsDnsServiceContainerGet(&mdns->services, service_idx);
    if (MdnsDnsServiceTakeUpdate(service)) {
      MdnsAddParsedService(mdns, service);
    }
  }
}

static void ReceiveAndProcess(MdnsImplLwip* mdns, uint32_t timeout_ms, bool stop_when_complete) {
  static uint8_t rx_buf[MDNS_DNS_RX_BUF_SIZE];

  const bool is_pairing_on = PairingBrowseIsOn(mdns);

  // An earlier window already got everything and waited out the grace period
  if (stop_when_complete && BrowseIsComplete(mdns, is_pairing_on)) {
    return;
  }

  const TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);
  bool is_complete          = false;
  TickType_t grace_deadline = 0;

  while (!BrowseShouldAbort(mdns)) {
    PairingAnnounceTick(mdns);

    const TickType_t now = xTaskGetTickCount();
    if ((int32_t)(deadline - now) <= 0) {
      break;
    }

    if (is_complete && ((int32_t)(grace_deadline - now) <= 0)) {
      break;
    }

    const TickType_t wait_until
        = (is_complete && ((int32_t)(grace_deadline - deadline) < 0)) ? grace_deadline : deadline;
    const ssize_t n = BrowseSocketReceive(mdns, wait_until, rx_buf, sizeof(rx_buf));
    if (n < 0) {
      break;
    }

    // Slice timeout: re-check abort and deadline
    if (n == 0) {
      continue;
    }

    ProcessPacket(mdns, rx_buf, (size_t)n, is_pairing_on);

    if (stop_when_complete) {
      const bool is_now_complete = BrowseIsComplete(mdns, is_pairing_on);
      if (is_now_complete && !is_complete) {
        grace_deadline = xTaskGetTickCount() + pdMS_TO_TICKS(kCompleteGraceMs);
      }

      is_complete = is_now_complete;
    }
  }
}

static uint32_t GetUpdateIntervalMs(void) {
  const uint32_t range = (kMdnsBrowseIntervalMaxSeconds - kMdnsBrowseIntervalMinSeconds) * 1000u;
  return kMdnsBrowseIntervalMinSeconds * 1000u + (uint32_t)(rand() % range);
}

// Asks for the instances of the service. The windows end early once every tracked service is complete, instead of
// after the whole wait
static void DiscoverInstances(MdnsImplLwip* mdns) {
  SendPtrQuery(mdns);
  if (PairingBrowseIsOn(mdns)) {
    SendPairingPtrQuery(mdns);
  }

  ReceiveAndProcess(mdns, kQueryTimeoutMs, true);
}

// Resolve step (RFC 6763 §4): responders do not reliably bundle SRV/TXT with the PTR answers, so ask for the missing
// ones. The delay spaces out the multicast sends
static void ResolveInstances(MdnsImplLwip* mdns) {
  const size_t services_count = MdnsDnsServiceContainerGetSize(&mdns->services);
  for (size_t service_idx = 0; service_idx < services_count && !BrowseShouldAbort(mdns); service_idx++) {
    const MdnsDnsService* const service = MdnsDnsServiceContainerGet(&mdns->services, service_idx);
    if (!service->has_srv || !service->has_txt) {
      SendResolveQuery(mdns, service->instance_name);
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }

  // The TXT record is all that a pairing request is read from
  if (PairingBrowseIsOn(mdns)) {
    const size_t pairing_services_count = MdnsDnsServiceContainerGetSize(&mdns->pairing_services);
    for (size_t service_idx = 0; service_idx < pairing_services_count && !BrowseShouldAbort(mdns); service_idx++) {
      const MdnsDnsService* const service = MdnsDnsServiceContainerGet(&mdns->pairing_services, service_idx);
      if (!service->has_txt) {
        SendPairingResolveQuery(mdns, service->instance_name);
        vTaskDelay(pdMS_TO_TICKS(20));
      }
    }
  }

  ReceiveAndProcess(mdns, kQueryTimeoutMs, true);
}

// Address step: ask for the A record of every host that is known from its SRV but has no IP yet
static void ResolveHostAddresses(MdnsImplLwip* mdns) {
  const size_t services_count = MdnsDnsServiceContainerGetSize(&mdns->services);
  for (size_t service_idx = 0; service_idx < services_count && !BrowseShouldAbort(mdns); service_idx++) {
    const MdnsDnsService* const service = MdnsDnsServiceContainerGet(&mdns->services, service_idx);
    if (service->has_srv && !service->has_ip) {
      SendHostAddressQuery(mdns, service->host);
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }

  ReceiveAndProcess(mdns, kQueryTimeoutMs, true);
}

// Same services: a PTR seen above may only get its SRV/TXT in this longer window. Reports what it found, unless the
// cycle was cut short
static void ListenForUpdates(MdnsImplLwip* mdns) {
  ReceiveAndProcess(mdns, GetUpdateIntervalMs(), false);
  if (!BrowseShouldAbort(mdns)) {
    ShipMdnsNotifyEntries(mdns->owner);
    NotifyPairingEntries(mdns);
  }
}

// One browse cycle: PTR, resolve, address, notify, then the long listen window. Returns false if a link change or
// Stop() cut it short, so the caller starts over
static bool RunBrowseCycle(MdnsImplLwip* mdns) {
  if (!mdns->is_mcast_joined) {
    JoinMulticastGroup(mdns);
  }

  ShipMdnsResetEntries(mdns->owner);
  // Reset the correlation state: a service that is gone must not reappear from an earlier cycle
  MdnsDnsServiceContainerClear(&mdns->services);
  MdnsDnsServiceContainerClear(&mdns->pairing_services);

  DiscoverInstances(mdns);
  ResolveInstances(mdns);
  ResolveHostAddresses(mdns);

  // A cycle cut short by a link change is partial: start over instead of reporting it
  if (BrowseShouldAbort(mdns)) {
    return false;
  }

  ShipMdnsNotifyEntries(mdns->owner);
  NotifyPairingEntries(mdns);
  ListenForUpdates(mdns);

  return true;
}

static void* MdnsBrowserLoop(void* parameters) {
  MdnsImplLwip* const mdns   = (MdnsImplLwip*)parameters;
  bool is_link_down_reported = false;

  while (!mdns->cancel) {
    if (!LinkIsUp(mdns)) {
      // No link: report an empty list once so the node stops dialing stale entries, then idle until the link is back
      if (!is_link_down_reported) {
        ShipMdnsResetEntries(mdns->owner);
        ShipMdnsNotifyEntries(mdns->owner);
        is_link_down_reported = true;
      }

      vTaskDelay(pdMS_TO_TICKS(kLinkDownPollMs));
      continue;
    }

    is_link_down_reported = false;
    mdns->cycle_ip4       = NetifIp4(mdns);
    RearmPairingAnnouncement(mdns);

    // From here on the cycle sees the pairing browse that asked for it
    mdns->is_browse_restart_wanted = false;

    RunBrowseCycle(mdns);
  }

  return NULL;
}

// Writes "key=value" of a TXT item into buf.
// Returns its length, or -1 if it does not fit buf or is longer than max_len
static int FormatTxtItem(const ShipMdnsTxtItem* item, char* buf, size_t buf_size, size_t max_len) {
  const int n = snprintf(buf, buf_size, "%s=%s", item->key, item->value);
  if ((n <= 0) || ((size_t)n >= buf_size) || ((size_t)n > max_len)) {
    return -1;
  }

  return n;
}

// Writes the TXT record in its wire format (length prefixed strings) into buf.
// Returns its length. A string that does not fit is left out
static size_t EncodeTxtRecord(const ShipMdnsTxtItem* items, uint8_t* buf, size_t buf_size) {
  char text[MDNS_TXT_STRING_MAX_SIZE + 1u];
  size_t len = 0;

  for (const ShipMdnsTxtItem* item = items; (items != NULL) && (item->key != NULL); item++) {
    const int n = FormatTxtItem(item, text, sizeof(text), MDNS_TXT_STRING_MAX_SIZE);
    if ((n < 0) || (len + 1u + (size_t)n > buf_size)) {
      continue;
    }

    buf[len++] = (uint8_t)n;
    memcpy(&buf[len], text, (size_t)n);
    len += (size_t)n;
  }

  return len;
}

// Replaces the name of the host and of the SHIP service
static void SetName(MdnsImplLwip* mdns, const char* name) {
  EEBUS_MUTEX_LOCK(mdns->name_lock);
  snprintf(mdns->name, sizeof(mdns->name), "%s", name);
  EEBUS_MUTEX_UNLOCK(mdns->name_lock);
}

// Copies the name, so that a replacement during a send does not change what is sent
static void CopyName(MdnsImplLwip* mdns, char (*name)[MDNS_LABEL_MAXLEN + 1]) {
  EEBUS_MUTEX_LOCK(mdns->name_lock);
  snprintf(*name, sizeof(*name), "%s", mdns->name);
  EEBUS_MUTEX_UNLOCK(mdns->name_lock);
}

// Sends the records of a service of this device in one response.
// The response is sent from the browse socket (source port 5353),
// as the responder of lwIP does.
// It is the announcement, the answer to a query or, with a TTL of zero,
// the goodbye that tells the other hosts to drop the service from their
// caches (RFC 6762 section 10.1).
// Sends nothing when the socket is closed or the network is down,
// as there is nobody to tell.
// with_host_address adds the A record of the host name.
static void SendServiceRecords(
    MdnsImplLwip* mdns,
    const char* instance_name,
    const char* service_name,
    uint16_t port,
    const ShipMdnsTxtItem* txt_items,
    uint32_t ttl_seconds,
    bool with_host_address
) {
  const u32_t ip4 = NetifIp4(mdns);
  if ((mdns->browse_sock < 0) || !LinkIsUp(mdns) || (ip4 == 0)) {
    return;
  }

  uint8_t* const txt = (uint8_t*)EEBUS_MALLOC(MDNS_PAIRING_TXT_MAX_SIZE);
  if (txt == NULL) {
    return;
  }

  char host_name[MDNS_LABEL_MAXLEN + 1];
  CopyName(mdns, &host_name);

  ip4_addr_t addr;
  ip4_addr_set_u32(&addr, ip4);

  const uint8_t ip[4] = {ip4_addr1(&addr), ip4_addr2(&addr), ip4_addr3(&addr), ip4_addr4(&addr)};

  const MdnsDnsServiceResponse response = {
      .instance_name    = instance_name,
      .service_name     = service_name,
      .host_name        = host_name,
      .port             = port,
      .txt              = txt,
      .txt_len          = EncodeTxtRecord(txt_items, txt, MDNS_PAIRING_TXT_MAX_SIZE),
      .ip               = with_host_address ? ip : NULL,
      .ttl_seconds      = ttl_seconds,
      .host_ttl_seconds = (ttl_seconds > 0) ? kMdnsHostDnsTtlSeconds : 0,
  };

  const size_t len   = MdnsDnsBuildServiceResponse(NULL, 0, &response);
  uint8_t* const buf = (len > 0) ? (uint8_t*)EEBUS_MALLOC(len) : NULL;
  if ((buf != NULL) && (MdnsDnsBuildServiceResponse(buf, len, &response) == len)) {
    BrowseSocketSend(mdns, buf, len);
  }

  EEBUS_FREE(buf);
  EEBUS_FREE(txt);
}

// Sends the goodbye of the SHIP service.
// The responder of lwIP does not send one when the service is removed
// or the device stops.
static void SendShipGoodbye(MdnsImplLwip* mdns, bool with_host_address) {
  char name[MDNS_LABEL_MAXLEN + 1];
  CopyName(mdns, &name);

  SendServiceRecords(
      mdns,
      name,
      kShipServiceName,
      mdns->info->port,
      ShipMdnsGetTxtItems(mdns->owner),
      0,
      with_host_address
  );
}

// Sends the announced request, or its goodbye.
// The caller holds pairing_lock.
static void SendPairingRecords(MdnsImplLwip* mdns, bool is_goodbye) {
  const ShipMdnsPairingService* const pairing = mdns->pairing;
  if (pairing != NULL) {
    SendServiceRecords(
        mdns,
        pairing->instance_name,
        kShipPairingServiceName,
        pairing->port,
        pairing->txt,
        is_goodbye ? 0 : pairing->ttl_seconds,
        !is_goodbye
    );
  }
}

// Sends the next announcement of the request if it is due.
// The caller holds pairing_lock.
static void AnnouncePairingIfDue(MdnsImplLwip* mdns) {
  if ((mdns->pairing == NULL) || (mdns->pairing_announces_left == 0)) {
    return;
  }

  // Wrap-safe comparison: negative while the next announcement is still in the future
  if ((int32_t)(xTaskGetTickCount() - mdns->pairing_next_announce_tick) < 0) {
    return;
  }

  SendPairingRecords(mdns, false);
  mdns->pairing_announces_left--;
  mdns->pairing_next_announce_tick = xTaskGetTickCount() + pdMS_TO_TICKS(kPairingAnnounceIntervalMs);
}

// Called by the browse thread between its receives
static void PairingAnnounceTick(MdnsImplLwip* mdns) {
  EEBUS_MUTEX_LOCK(mdns->pairing_lock);
  AnnouncePairingIfDue(mdns);
  EEBUS_MUTEX_UNLOCK(mdns->pairing_lock);
}

// Announces the request again, twice: the network or the address may have changed, and the peers that were away
// missed the earlier announcement
static void RearmPairingAnnouncement(MdnsImplLwip* mdns) {
  EEBUS_MUTEX_LOCK(mdns->pairing_lock);
  if (mdns->pairing != NULL) {
    mdns->pairing_announces_left     = kPairingAnnounceCount;
    mdns->pairing_next_announce_tick = xTaskGetTickCount();
  }

  EEBUS_MUTEX_UNLOCK(mdns->pairing_lock);
}

// Answers a query that asks for the announced request. Other packets, and every packet while no request is announced,
// are left alone
static void AnswerPairingQuery(MdnsImplLwip* mdns, const uint8_t* buf, size_t len) {
  EEBUS_MUTEX_LOCK(mdns->pairing_lock);
  if ((mdns->pairing != NULL)
      && MdnsDnsQueryAsksForService(buf, len, kShipPairingServiceName, mdns->pairing->instance_name)) {
    SendPairingRecords(mdns, false);
  }

  EEBUS_MUTEX_UNLOCK(mdns->pairing_lock);
}

// Withdraws the announced request with a goodbye (section 5.5) and forgets it: nothing reads it after this
static void WithdrawPairing(MdnsImplLwip* mdns) {
  EEBUS_MUTEX_LOCK(mdns->pairing_lock);
  SendPairingRecords(mdns, true);
  mdns->pairing                = NULL;
  mdns->pairing_announces_left = 0;
  EEBUS_MUTEX_UNLOCK(mdns->pairing_lock);
}

// Called by lwIP on the tcpip thread, with the tcpip core lock held, when probing of the host and service names has
// ended (result is MDNS_PROBING_SUCCESSFUL or MDNS_PROBING_CONFLICT). Only a conflict needs a reaction: the host and
// the service get a new name after another device answered a probe for the old one.
// Appends "-2", "-3", ... to the configured name. lwIP only reports the conflict and then stops probing,
// so without this the responder would never announce or answer anything.
static void NameResultCallback(struct netif* netif, u8_t result) {
  MdnsImplLwip* const mdns = active_mdns;
  if ((mdns == NULL) || (mdns->netif != netif)) {
    return;
  }

  if (result != MDNS_PROBING_CONFLICT) {
    return;
  }

  char suffix[8];
  char name[MDNS_LABEL_MAXLEN + 1];

  mdns->conflict_count++;
  snprintf(suffix, sizeof(suffix), "-%u", (unsigned)mdns->conflict_count + 1u);

  const size_t suffix_len = strlen(suffix);
  size_t base_len         = strlen(mdns->info->service_name);
  if (base_len > (MDNS_LABEL_MAXLEN - suffix_len)) {
    base_len = MDNS_LABEL_MAXLEN - suffix_len;
  }

  snprintf(name, sizeof(name), "%.*s%s", (int)base_len, mdns->info->service_name, suffix);
  MDNS_DEBUG_PRINTF("%s, Warning! Name conflict, renaming to %s\n", __func__, name);
  SetName(mdns, name);

  // rename_netif() and rename_service() both restart the probing
  mdns_resp_rename_netif(mdns->netif, name);
  if (mdns->service_slot >= 0) {
    mdns_resp_rename_service(mdns->netif, mdns->service_slot, name);
  }
}

// Gives lwIP the items of a TXT record.
// lwIP keeps each item as a label of its domain structure, and mdns_resp_add_service_txtitem() rejects one longer
// than MDNS_LABEL_MAXLEN (63) with ERR_VAL. That is the limit here, not the 255 bytes of a TXT string
// (MDNS_TXT_STRING_MAX_SIZE, used for the pairing announcement, which is encoded here and not by lwIP).
// An item that does not fit is left out of the record.
static void AddTxtItems(struct mdns_service* service, const ShipMdnsTxtItem* items) {
  for (const ShipMdnsTxtItem* item = items; item->key != NULL; item++) {
    char buf[MDNS_LABEL_MAXLEN + 1u];
    const int n = FormatTxtItem(item, buf, sizeof(buf), MDNS_LABEL_MAXLEN);
    if (n < 0) {
      MDNS_DEBUG_PRINTF(
          "%s, Warning! TXT item \"%s\" is longer than %u bytes, left out\n",
          __func__,
          item->key,
          (unsigned)MDNS_LABEL_MAXLEN
      );
      continue;
    }

    const err_t err = mdns_resp_add_service_txtitem(service, buf, (u8_t)n);
    if (err != ERR_OK) {
      MDNS_DEBUG_PRINTF("%s, Warning! lwIP rejected the TXT item \"%s\": %d\n", __func__, item->key, (int)err);
    }
  }
}

static void TxtRecordCallback(struct mdns_service* service, void* txt_userdata) {
  const MdnsImplLwip* const mdns = (const MdnsImplLwip*)txt_userdata;

  AddTxtItems(service, ShipMdnsGetTxtItems(mdns->owner));
}

static EebusError RegisterService(ShipMdnsImplObject* self) {
  MdnsImplLwip* const mdns = MDNS_IMPL_LWIP(self);

  LOCK_TCPIP_CORE();
  const s8_t slot = mdns_resp_add_service(
      mdns->netif,
      mdns->info->service_name,
      kShipServiceType,
      DNSSD_PROTO_TCP,
      mdns->info->port,
      (u32_t)kMdnsServiceDnsTtlSeconds,
      TxtRecordCallback,
      mdns
  );
  UNLOCK_TCPIP_CORE();

  if (slot < 0) {
    MDNS_DEBUG_PRINTF("mdns_resp_add_service() failed: %d\n", slot);
    return kEebusErrorInit;
  }

  mdns->service_slot = slot;
  return kEebusErrorOk;
}

static void DeregisterService(ShipMdnsImplObject* self) {
  MdnsImplLwip* const mdns = MDNS_IMPL_LWIP(self);
  if (mdns->service_slot < 0) {
    return;
  }

  SendShipGoodbye(mdns, false);

  LOCK_TCPIP_CORE();
  mdns_resp_del_service(mdns->netif, (u8_t)mdns->service_slot);
  UNLOCK_TCPIP_CORE();

  mdns->service_slot = -1;
}

// Checks that a request can be announced: its instance name is a DNS label, and its TXT record fits one packet. Returns
// kEebusErrorInputSize if it does not
static EebusError CheckPairingService(const ShipMdnsPairingService* service) {
  const size_t name_len = strlen(service->instance_name);
  if (!MdnsDnsIsLabelLength(name_len)) {
    return kEebusErrorInputSize;
  }

  size_t total = 0;
  for (const ShipMdnsTxtItem* item = service->txt; item->key != NULL; item++) {
    // One string is a length byte and "key=value"
    const size_t item_size = strlen(item->key) + 1u + strlen(item->value);
    if (item_size > MDNS_TXT_STRING_MAX_SIZE) {
      return kEebusErrorInputSize;
    }

    total += 1u + item_size;
  }

  return (total <= MDNS_PAIRING_TXT_MAX_SIZE) ? kEebusErrorOk : kEebusErrorInputSize;
}

static EebusError StartPairingBrowse(ShipMdnsImplObject* self) {
  MdnsImplLwip* const mdns = MDNS_IMPL_LWIP(self);

  // The cycle that is running did not ask for pairing requests: start a new one instead of waiting for its end
  mdns->is_browse_restart_wanted = true;
  return kEebusErrorOk;
}

static void StopPairingBrowse(ShipMdnsImplObject* self) {
  // The browse thread stops looking for pairing requests at the end of its cycle: ShipMdnsIsPairingBrowseOn() is false
  UNUSED(self);
}

static EebusError RegisterPairingService(ShipMdnsImplObject* self, const ShipMdnsPairingService* service) {
  MdnsImplLwip* const mdns = MDNS_IMPL_LWIP(self);

  if (!mdns->is_resp_netif_added) {
    return kEebusErrorInit;
  }

  const EebusError check_err = CheckPairingService(service);
  if (check_err != kEebusErrorOk) {
    return check_err;
  }

  EEBUS_MUTEX_LOCK(mdns->pairing_lock);
  mdns->pairing                    = service;
  mdns->pairing_announces_left     = kPairingAnnounceCount;
  mdns->pairing_next_announce_tick = xTaskGetTickCount();
  AnnouncePairingIfDue(mdns);
  EEBUS_MUTEX_UNLOCK(mdns->pairing_lock);

  return kEebusErrorOk;
}

static void DeregisterPairingService(ShipMdnsImplObject* self) {
  WithdrawPairing(MDNS_IMPL_LWIP(self));
}

static void RemoveRespNetif(MdnsImplLwip* mdns) {
  if (!mdns->is_resp_netif_added) {
    return;
  }

  LOCK_TCPIP_CORE();
  active_mdns = NULL;
  mdns_resp_remove_netif(mdns->netif);
  UNLOCK_TCPIP_CORE();

  mdns->is_resp_netif_added = false;
}

// Sets SOF_REUSEADDR on the UDP PCB that mdns_resp_init() has just bound to port 5353, so that the browse socket can
// bind to the same port. The PCB is private to mdns.c. The caller holds the tcpip core lock.
static void MdnsResponderAllowPortSharing(void) {
#if LWIP_SO_REUSE
  for (struct udp_pcb* pcb = udp_pcbs; pcb != NULL; pcb = pcb->next) {
    if (pcb->local_port == MDNS_PORT) {
      ip_set_option(pcb, SOF_REUSEADDR);
    }
  }
#endif
}

// Initializes the responder once per boot: lwIP cannot deinitialize it, and a second mdns_resp_init() leaks its PCB
// and a netif client data id. The caller holds the tcpip core lock.
static void MdnsResponderInitOnce(void) {
  static bool is_initialized = false;

  if (!is_initialized) {
    mdns_resp_init();
    mdns_resp_register_name_result_cb(NameResultCallback);
    MdnsResponderAllowPortSharing();
    is_initialized = true;
  }
}

// Starts the responder and the browse thread. On a failure it leaves what it already did in place: Start() stops it
static EebusError TryStart(ShipMdnsImplObject* self) {
  MdnsImplLwip* const mdns = MDNS_IMPL_LWIP(self);

  // Every start begins a new run: a Stop() before it left the flag set
  mdns->cancel = false;

  // netif_default was NULL at construction if the network was not up yet, and mdns_resp_* need it: refresh it here
  if (mdns->netif == NULL) {
    mdns->netif = netif_default;
  }

  if (mdns->netif == NULL) {
    MDNS_DEBUG_PRINTF("Start(): no default netif\n");
    return kEebusErrorInit;
  }

  mdns->conflict_count = 0;
  SetName(mdns, mdns->info->service_name);

  LOCK_TCPIP_CORE();
  MdnsResponderInitOnce();
  const err_t add_err = mdns_resp_add_netif(mdns->netif, mdns->info->service_name, (u32_t)kMdnsHostDnsTtlSeconds);

  // RemoveRespNetif() does not clear it after a failed add, so publish it only on success
  active_mdns = (add_err == ERR_OK) ? mdns : NULL;
  UNLOCK_TCPIP_CORE();

  if (add_err != ERR_OK) {
    MDNS_DEBUG_PRINTF("mdns_resp_add_netif() failed: %d\n", add_err);
    return kEebusErrorInit;
  }

  mdns->is_resp_netif_added = true;

  EebusError err = RegisterService(self);
  if (err != kEebusErrorOk) {
    return err;
  }

  err = OpenBrowseSocket(mdns);
  if (err != kEebusErrorOk) {
    return err;
  }

  mdns->thread = EebusThreadCreate(MdnsBrowserLoop, mdns, EEBUS_MDNS_BROWSE_STACK_SIZE, "MdnsBrowse");
  return (mdns->thread != NULL) ? kEebusErrorOk : kEebusErrorThread;
}

static EebusError Start(ShipMdnsImplObject* self) {
  MDNS_DEBUG_PRINTF("ship_mdns_lwip: Start() invoked\n");

  const EebusError err = TryStart(self);
  if (err != kEebusErrorOk) {
    Stop(self);
  }

  return err;
}

static void Stop(ShipMdnsImplObject* self) {
  MdnsImplLwip* const mdns = MDNS_IMPL_LWIP(self);

  mdns->cancel = true;

  // The devices on the network drop what this device announced, instead of showing it until its TTL runs out.
  // It needs the browse socket, so it comes first
  if (mdns->is_resp_netif_added) {
    WithdrawPairing(mdns);
    SendShipGoodbye(mdns, true);
  }

  // Close the browse socket to unblock lwip_recv() in the browse loop
  if (mdns->browse_sock >= 0) {
    lwip_close(mdns->browse_sock);
    mdns->browse_sock = -1;
  }

  if (mdns->thread != NULL) {
    EEBUS_THREAD_JOIN(mdns->thread);
    EebusThreadDelete(mdns->thread);
    mdns->thread = NULL;
  }

  DeregisterService(self);
  RemoveRespNetif(mdns);
}
