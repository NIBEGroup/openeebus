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
 * @brief SHIP mDNS abstraction: the part of the mDNS module that does not depend on the platform, see
 *        ship_mdns_impl.h
 */

#include <string.h>

#include "src/common/array_util.h"
#include "src/common/debug.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_malloc.h"
#include "src/common/eebus_mutex/eebus_mutex.h"
#include "src/common/string_util.h"
#include "src/common/vector.h"
#include "src/ship/api/ship_mdns_interface.h"
#include "src/ship/api/ship_pairing_entry.h"
#include "src/ship/mdns/mdns_debug.h"
#include "src/ship/mdns/ship_mdns.h"
#include "src/ship/mdns/ship_mdns_impl.h"

#if MDNS_DEBUG
#define MDNS_DEBUG_PRINTF(fmt, ...) DebugPrintf(fmt, ##__VA_ARGS__)
#else
#define MDNS_DEBUG_PRINTF(fmt, ...)
#endif

static const char* kShipServicePath   = "/ship/";
static const char* kShipServiceTxtVer = "1";

struct ShipMdns {
  /** Implements the ShipMdns Interface */
  ShipMdnsObject obj;

  ShipMdnsServiceInfo info; /**< Strings and device info are owned */

  ShipMdnsTxtItem* txt; /**< TXT record, owned, ends with an item whose key is NULL */

  OnMdnsEntriesFoundCallback on_entries_found_cb;
  void* context;

  Vector* found_entries;
  volatile bool is_stopped;

  ShipMdnsImplObject* impl;

  // SHIP Pairing Service. The callback belongs to pairing_mutex: the browse thread reads it, the node sets it
  EebusMutexObject* pairing_mutex;
  OnShipPairingEntriesFoundCallback pairing_cb; /**< NULL unless a pairing browse is on */
  void* pairing_ctx;
  Vector* pairing_found_entries; /**< ShipPairingEntry, only used by the browse thread */

  ShipPairingEntry* pairing_entry;        /**< The announced request, owned, NULL if none */
  ShipMdnsTxtItem* pairing_txt;           /**< Its TXT record, owned, the values belong to pairing_entry */
  ShipMdnsPairingService pairing_service; /**< What the implementation announces */
};

#define SHIP_MDNS(obj) ((ShipMdns*)(obj))

static void Destruct(ShipMdnsObject* self);
static EebusError Start(ShipMdnsObject* self);
static void Stop(ShipMdnsObject* self);
static EebusError RegisterService(ShipMdnsObject* self);
static void DeregisterService(ShipMdnsObject* self);
static void SetAutoaccept(ShipMdnsObject* self, bool autoaccept);
static EebusError StartPairingBrowse(ShipMdnsObject* self, OnShipPairingEntriesFoundCallback cb, void* ctx);
static void StopPairingBrowse(ShipMdnsObject* self);
static EebusError RegisterPairingService(ShipMdnsObject* self, const ShipPairingEntry* entry);
static void DeregisterPairingService(ShipMdnsObject* self);
static bool SupportsPairing(ShipMdnsObject* self);
static void FreeAnnouncedPairing(ShipMdns* mdns);

static const ShipMdnsInterface kShipMdnsMethods = {
    .destruct           = Destruct,
    .start              = Start,
    .stop               = Stop,
    .register_service   = RegisterService,
    .deregister_service = DeregisterService,
    .set_autoaccept     = SetAutoaccept,

    .start_pairing_browse       = StartPairingBrowse,
    .stop_pairing_browse        = StopPairingBrowse,
    .register_pairing_service   = RegisterPairingService,
    .deregister_pairing_service = DeregisterPairingService,
    .supports_pairing           = SupportsPairing,
};

// The values do not change after the construction, except "register": SetAutoaccept() updates it
static bool InitTxtItems(ShipMdns* self) {
  const ShipMdnsServiceInfo* const info = &self->info;
  if ((info->ski == NULL) || (info->service_name == NULL) || (info->device_info == NULL)) {
    return false;
  }

  const ShipMdnsTxtItem items[] = {
      { "txtvers",       kShipServiceTxtVer},
      {      "id",       info->service_name},
      {    "path",         kShipServicePath},
      {     "ski",                info->ski},
      {"register",                  "false"},
      {   "brand", info->device_info->brand},
      {    "type",  info->device_info->type},
      {   "model", info->device_info->model},
      {      NULL,                     NULL},
  };

  self->txt = (ShipMdnsTxtItem*)ArrayCopy(items, ARRAY_SIZE(items), sizeof(items[0]));
  return self->txt != NULL;
}

static EebusError ShipMdnsConstruct(
    ShipMdns* self,
    const char* ski,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    OnMdnsEntriesFoundCallback cb,
    void* ctx
) {
  SHIP_MDNS_INTERFACE(self) = &kShipMdnsMethods;

  self->info.ski            = StringCopy(ski);
  self->info.device_info    = EebusDeviceInfoCopy(device_info);
  self->info.service_name   = StringCopy(service_name);
  self->info.port           = port;
  self->on_entries_found_cb = cb;
  self->context             = ctx;
  self->is_stopped          = false;
  self->impl                = NULL;
  self->found_entries       = VectorCreateWithDeallocator(MdnsEntryDeallocator);
  self->txt                 = NULL;

  self->pairing_mutex         = EebusMutexCreate();
  self->pairing_cb            = NULL;
  self->pairing_ctx           = NULL;
  self->pairing_found_entries = VectorCreateWithDeallocator(ShipPairingEntryDeallocator);
  self->pairing_entry         = NULL;
  self->pairing_txt           = NULL;

  if ((self->found_entries == NULL) || (self->pairing_mutex == NULL) || (self->pairing_found_entries == NULL)
      || !InitTxtItems(self)) {
    return kEebusErrorMemoryAllocate;
  }

  self->impl = ShipMdnsImplCreate(self);
  return (self->impl != NULL) ? kEebusErrorOk : kEebusErrorMemoryAllocate;
}

ShipMdnsObject* ShipMdnsCreate(
    const char* ski,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    OnMdnsEntriesFoundCallback cb,
    void* ctx
) {
  ShipMdns* const mdns = (ShipMdns*)EEBUS_MALLOC(sizeof(ShipMdns));
  if (mdns == NULL) {
    return NULL;
  }

  if (ShipMdnsConstruct(mdns, ski, device_info, service_name, port, cb, ctx) != kEebusErrorOk) {
    MdnsDelete(SHIP_MDNS_OBJECT(mdns));
    return NULL;
  }

  return SHIP_MDNS_OBJECT(mdns);
}

void Destruct(ShipMdnsObject* self) {
  ShipMdns* const mdns = SHIP_MDNS(self);

  // The implementation may still call back until it is stopped
  Stop(self);
  ShipMdnsImplDelete(mdns->impl);
  mdns->impl = NULL;

  FreeAnnouncedPairing(mdns);
  if (mdns->pairing_found_entries != NULL) {
    VectorFreeElements(mdns->pairing_found_entries);
    VectorDestruct(mdns->pairing_found_entries);
    EEBUS_FREE(mdns->pairing_found_entries);
    mdns->pairing_found_entries = NULL;
  }

  EebusMutexDelete(mdns->pairing_mutex);
  mdns->pairing_mutex = NULL;

  if (mdns->found_entries != NULL) {
    VectorFreeElements(mdns->found_entries);
    VectorDestruct(mdns->found_entries);
    EEBUS_FREE(mdns->found_entries);
    mdns->found_entries = NULL;
  }

  ArrayRelease(mdns->txt);
  mdns->txt = NULL;

  EebusDeviceInfoDelete((EebusDeviceInfo*)mdns->info.device_info);
  mdns->info.device_info = NULL;

  StringDelete((char*)mdns->info.ski);
  mdns->info.ski = NULL;

  StringDelete((char*)mdns->info.service_name);
  mdns->info.service_name = NULL;
}

EebusError Start(ShipMdnsObject* self) {
  ShipMdns* const mdns = SHIP_MDNS(self);

  mdns->is_stopped = false;
  return SHIP_MDNS_IMPL_START(mdns->impl);
}

void Stop(ShipMdnsObject* self) {
  ShipMdns* const mdns = SHIP_MDNS(self);

  mdns->is_stopped = true;
  if (mdns->impl != NULL) {
    // The request and the browse go with the service: the node announces and browses again after a start. The
    // implementation withdraws the request while its responder still runs
    DeregisterPairingService(self);
    StopPairingBrowse(self);

    SHIP_MDNS_IMPL_STOP(mdns->impl);
  }
}

EebusError RegisterService(ShipMdnsObject* self) {
  return SHIP_MDNS_IMPL_REGISTER_SERVICE(SHIP_MDNS(self)->impl);
}

void DeregisterService(ShipMdnsObject* self) {
  SHIP_MDNS_IMPL_DEREGISTER_SERVICE(SHIP_MDNS(self)->impl);
}

void SetAutoaccept(ShipMdnsObject* self, bool autoaccept) {
  for (ShipMdnsTxtItem* item = SHIP_MDNS(self)->txt; item->key != NULL; item++) {
    if (strcmp(item->key, "register") == 0) {
      item->value = autoaccept ? "true" : "false";
      break;
    }
  }
}

// Creates the TXT record of a request, in the order of table 1 ("txtvers" has to be the first, section 5.4). The values
// belong to the entry. Returns NULL if the entry lacks a key or the memory is out
static ShipMdnsTxtItem* CreatePairingTxtItems(const ShipPairingEntry* entry) {
  const size_t count = ShipPairingEntryGetTxtPairCount();

  ShipMdnsTxtItem* const items = (ShipMdnsTxtItem*)EEBUS_MALLOC((count + 1u) * sizeof(ShipMdnsTxtItem));
  if (items == NULL) {
    return NULL;
  }

  for (size_t i = 0; i < count; i++) {
    items[i].key   = ShipPairingEntryGetTxtKey(i);
    items[i].value = ShipPairingEntryGetTxtValue(entry, i);
    if ((items[i].key == NULL) || (items[i].value == NULL)) {
      MDNS_DEBUG_PRINTF("shippairing TXT record is incomplete, not announcing\n");
      EEBUS_FREE(items);
      return NULL;
    }
  }

  items[count].key   = NULL;
  items[count].value = NULL;

  return items;
}

static void FreeAnnouncedPairing(ShipMdns* mdns) {
  if (mdns->pairing_txt != NULL) {
    EEBUS_FREE(mdns->pairing_txt);
    mdns->pairing_txt = NULL;
  }

  ShipPairingEntryDelete(mdns->pairing_entry);
  mdns->pairing_entry = NULL;
}

EebusError StartPairingBrowse(ShipMdnsObject* self, OnShipPairingEntriesFoundCallback cb, void* ctx) {
  ShipMdns* const mdns = SHIP_MDNS(self);

  if (cb == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  EEBUS_MUTEX_LOCK(mdns->pairing_mutex);
  mdns->pairing_cb  = cb;
  mdns->pairing_ctx = ctx;
  EEBUS_MUTEX_UNLOCK(mdns->pairing_mutex);

  const EebusError err = SHIP_MDNS_IMPL_START_PAIRING_BROWSE(mdns->impl);
  if (err != kEebusErrorOk) {
    EEBUS_MUTEX_LOCK(mdns->pairing_mutex);
    mdns->pairing_cb  = NULL;
    mdns->pairing_ctx = NULL;
    EEBUS_MUTEX_UNLOCK(mdns->pairing_mutex);
  }

  return err;
}

void StopPairingBrowse(ShipMdnsObject* self) {
  ShipMdns* const mdns = SHIP_MDNS(self);

  // A callback that the browse thread has already taken may still run after this returns
  EEBUS_MUTEX_LOCK(mdns->pairing_mutex);
  mdns->pairing_cb  = NULL;
  mdns->pairing_ctx = NULL;
  EEBUS_MUTEX_UNLOCK(mdns->pairing_mutex);

  SHIP_MDNS_IMPL_STOP_PAIRING_BROWSE(mdns->impl);
}

EebusError RegisterPairingService(ShipMdnsObject* self, const ShipPairingEntry* entry) {
  ShipMdns* const mdns = SHIP_MDNS(self);

  if (entry == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  // The implementation reads the request for as long as it is announced, and the caller may free its entry
  ShipPairingEntry* const copy = ShipPairingEntryCopy(entry);
  if (copy == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  ShipMdnsTxtItem* const txt = CreatePairingTxtItems(copy);
  if (txt == NULL) {
    ShipPairingEntryDelete(copy);
    return kEebusErrorInput;
  }

  // Section 5.5: a corrected request replaces the announced one, which is withdrawn first so that a goodbye goes out
  DeregisterPairingService(self);

  mdns->pairing_entry   = copy;
  mdns->pairing_txt     = txt;
  mdns->pairing_service = (ShipMdnsPairingService){
      .instance_name = ShipPairingEntryGetName(copy),
      .port          = SHIP_PAIRING_UNUSED_PORT,
      .ttl_seconds   = SHIP_PAIRING_DNS_TTL_SECONDS,
      .txt           = txt,
  };

  const EebusError err = SHIP_MDNS_IMPL_REGISTER_PAIRING_SERVICE(mdns->impl, &mdns->pairing_service);
  if (err != kEebusErrorOk) {
    FreeAnnouncedPairing(mdns);
  }

  return err;
}

void DeregisterPairingService(ShipMdnsObject* self) {
  ShipMdns* const mdns = SHIP_MDNS(self);
  if (mdns->pairing_entry == NULL) {
    return;
  }

  // The implementation does not read the request after this
  SHIP_MDNS_IMPL_DEREGISTER_PAIRING_SERVICE(mdns->impl);
  FreeAnnouncedPairing(mdns);
}

bool SupportsPairing(ShipMdnsObject* self) {
  UNUSED(self);
  return true;
}

bool ShipMdnsIsPairingBrowseOn(const ShipMdns* mdns) {
  return mdns->pairing_cb != NULL;
}

void ShipMdnsResetPairingEntries(ShipMdns* mdns) {
  VectorFreeElements(mdns->pairing_found_entries);
  VectorClear(mdns->pairing_found_entries);
}

ShipMdnsAddResult
ShipMdnsAddPairingEntry(ShipMdns* mdns, const char* instance_name, const char* txt, uint16_t txt_size) {
  // A NULL entry (out of memory) fails the parsing and is dropped like a malformed record
  ShipPairingEntry* const entry = ShipPairingEntryCreate(instance_name, SHIP_PAIRING_DOMAIN, 0);
  if (ShipPairingEntryParseTxtRecord(entry, txt, txt_size) != kEebusErrorOk) {
    ShipPairingEntryDelete(entry);
    return kShipMdnsAddResultDropped;
  }

  ShipMdnsAddResult result = kShipMdnsAddResultAdded;
  for (size_t i = 0; i < VectorGetSize(mdns->pairing_found_entries); i++) {
    ShipPairingEntry* const existing = (ShipPairingEntry*)VectorGetElement(mdns->pairing_found_entries, i);
    if ((existing != NULL) && (strcmp(ShipPairingEntryGetName(existing), instance_name) == 0)) {
      VectorRemove(mdns->pairing_found_entries, existing);
      ShipPairingEntryDelete(existing);
      result = kShipMdnsAddResultUpdated;
      break;
    }
  }

  VectorPushBack(mdns->pairing_found_entries, entry);
  return result;
}

void ShipMdnsNotifyPairingEntries(ShipMdns* mdns) {
  EEBUS_MUTEX_LOCK(mdns->pairing_mutex);
  const OnShipPairingEntriesFoundCallback cb = mdns->pairing_cb;

  void* const ctx = mdns->pairing_ctx;
  EEBUS_MUTEX_UNLOCK(mdns->pairing_mutex);

  // Never call back after Stop(): the owner may be tearing down the state the callback uses
  if (mdns->is_stopped || (cb == NULL)) {
    return;
  }

  Vector* const copy = VectorCreateWithDeallocator(ShipPairingEntryDeallocator);
  if (copy == NULL) {
    return;
  }

  for (size_t i = 0; i < VectorGetSize(mdns->pairing_found_entries); i++) {
    const ShipPairingEntry* const entry = (const ShipPairingEntry*)VectorGetElement(mdns->pairing_found_entries, i);

    // A NULL copy (out of memory) must not reach the callback's consumers
    ShipPairingEntry* const entry_copy = (entry != NULL) ? ShipPairingEntryCopy(entry) : NULL;
    if (entry_copy != NULL) {
      VectorPushBack(copy, entry_copy);
    }
  }

  if (VectorGetSize(copy) > 0) {
    cb(copy, ctx);
  } else {
    VectorFreeElements(copy);
    VectorDestruct(copy);
    EEBUS_FREE(copy);
  }
}

const ShipMdnsServiceInfo* ShipMdnsGetServiceInfo(const ShipMdns* mdns) {
  return &mdns->info;
}

const ShipMdnsTxtItem* ShipMdnsGetTxtItems(const ShipMdns* mdns) {
  return mdns->txt;
}

void ShipMdnsResetEntries(ShipMdns* mdns) {
  // VectorFreeElements() leaves the emptied slots counted: without VectorClear() the vector would grow with every cycle
  VectorFreeElements(mdns->found_entries);
  VectorClear(mdns->found_entries);
}

static MdnsEntry* FindMatchingEntry(const ShipMdns* mdns, const char* ski) {
  if (StringIsEmpty(ski)) {
    return NULL;
  }

  for (size_t i = 0; i < VectorGetSize(mdns->found_entries); i++) {
    MdnsEntry* const entry = (MdnsEntry*)VectorGetElement(mdns->found_entries, i);
    if (entry && !StringIsEmpty(MdnsEntryGetSki(entry)) && strcmp(MdnsEntryGetSki(entry), ski) == 0) {
      return entry;
    }
  }

  return NULL;
}

ShipMdnsAddResult ShipMdnsAddEntry(ShipMdns* mdns, MdnsEntry* entry) {
  const bool is_valid = MdnsEntryIsValid(entry);
  const bool is_self  = is_valid && (mdns->info.ski != NULL) && (strcmp(entry->ski, mdns->info.ski) == 0);

  if (!is_valid || is_self) {
    MDNS_DEBUG_PRINTF("Ignoring entry: %s (valid=%d self=%d)\n", entry->name, is_valid, is_self);
    MdnsEntryDelete(entry);
    return kShipMdnsAddResultDropped;
  }

  MdnsEntry* const existing_entry = FindMatchingEntry(mdns, entry->ski);
  if (existing_entry != NULL) {
    // Already tracked in this cycle: upsert, so a host that became known later (A record after SRV/TXT) is not lost
    MdnsEntrySetHost(existing_entry, entry->host);
    MdnsEntrySetPort(existing_entry, entry->port);
    MdnsEntryDelete(entry);
    return kShipMdnsAddResultUpdated;
  }

  MDNS_DEBUG_PRINTF("Discovered: %s ski=%s host=%s\n", entry->name, entry->ski, entry->host);
  VectorPushBack(mdns->found_entries, entry);
  return kShipMdnsAddResultAdded;
}

bool ShipMdnsRemoveEntry(ShipMdns* mdns, const char* name) {
  for (size_t i = 0; i < VectorGetSize(mdns->found_entries); i++) {
    MdnsEntry* const entry = (MdnsEntry*)VectorGetElement(mdns->found_entries, i);
    if ((entry != NULL) && (strcmp(entry->name, name) == 0)) {
      VectorRemove(mdns->found_entries, entry);
      MdnsEntryDelete(entry);
      return true;
    }
  }

  return false;
}

void ShipMdnsNotifyEntries(ShipMdns* mdns) {
  // Never call back after Stop(): the owner may be tearing down the state the callback uses
  if (mdns->is_stopped || (mdns->on_entries_found_cb == NULL)) {
    return;
  }

  Vector* const copy = VectorCreateWithDeallocator(MdnsEntryDeallocator);
  if (copy == NULL) {
    return;
  }

  for (size_t i = 0; i < VectorGetSize(mdns->found_entries); i++) {
    MdnsEntry* const entry = (MdnsEntry*)VectorGetElement(mdns->found_entries, i);
    if (entry == NULL) {
      continue;
    }

    // A NULL copy (out of memory) must not reach the callback's consumers
    MdnsEntry* const entry_copy = MdnsEntryCopy(entry);
    if (entry_copy != NULL) {
      VectorPushBack(copy, entry_copy);
    }
  }

  mdns->on_entries_found_cb(copy, mdns->context);
}
