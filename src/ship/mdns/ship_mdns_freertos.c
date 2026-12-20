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
 * @brief FreeRTOS specific Mdns implementation
 *
 * Supported netifs: WiFi station (WIFI_STA_DEF) and Ethernet
 * (ETH_DEF — covers W5500 SPI, RMII Ethernet, and similar drivers).
 */

#include "mdns.h"

#include "src/common/array_util.h"
#include "src/common/debug.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_device_info.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/common/freertos/freertos.h"
#include "src/common/freertos/semphr.h"
#include "src/ship/api/mdns_entry.h"
#include "src/ship/api/ship_mdns_interface.h"
#include "src/ship/api/ship_pairing_entry.h"
#include "src/ship/mdns/mdns_debug.h"
#include "src/ship/mdns/ship_mdns.h"

/** mDNS debug printf(), enabled whith MDNS_DEBUG = 1 */
#if MDNS_DEBUG
#define MDNS_DEBUG_PRINTF(fmt, ...) DebugPrintf(fmt, ##__VA_ARGS__)
#else
#define MDNS_DEBUG_PRINTF(fmt, ...)
#endif  // MDNS_DEBUG

static const char* kShipServiceType     = "_ship";
static const char* kShipServiceProtocol = "_tcp";
static const char* kShipServicePath     = "/ship/";
static const char* kShipServiceTxtVer   = "1";

/** SHIP Pairing Service, section 5.2 */
static const char* kShipPairingServiceType     = "_shippairing";
static const char* kShipPairingServiceProtocol = "_tcp";

/**
 * Section 5.3: the port of a shippairing SRV record is unused. It must never be
 * connected to and nothing is ever sent to it, but a port has to be published.
 */
static const uint16_t kShipPairingUnusedPort = 1;

static const uint32_t kMdnsQueryTimeoutMs = 5000;
static const size_t kMdnsQueryMaxResults  = 40;

typedef struct Mdns Mdns;

struct Mdns {
  /** Implements the Mdns Interface */
  ShipMdnsObject obj;

  OnMdnsEntriesFoundCallback on_entries_found_cb;
  void* context;

  bool cancel;
  const char* ski;
  EebusDeviceInfo* device_info;
  const char* service_name;
  uint16_t port;
  bool autoaccept;
  Vector* found_entries;
  EebusThreadObject* thread;
  SemaphoreHandle_t semaphore;
  bool service_registered;

  /** @brief SHIP Pairing Service, browsed in the same loop as SHIP itself */
  SemaphoreHandle_t pairing_mutex;
  OnShipPairingEntriesFoundCallback on_pairing_entries_found_cb;
  void* pairing_context;
  bool pairing_service_registered;
};

#define MDNS(obj) ((Mdns*)(obj))

static void Destruct(ShipMdnsObject* self);
static EebusError Start(ShipMdnsObject* self);
static void Stop(ShipMdnsObject* self);
static EebusError RegisterService(ShipMdnsObject* self);
static void DeregisterService(ShipMdnsObject* self);
static void SetAutoaccept(ShipMdnsObject* self, bool autoaccept);
static void MdnsNotifyFoundEntries(Mdns* mdns);
static EebusError StartPairingBrowse(ShipMdnsObject* self, OnShipPairingEntriesFoundCallback cb, void* ctx);
static void StopPairingBrowse(ShipMdnsObject* self);
static EebusError RegisterPairingService(ShipMdnsObject* self, const ShipPairingEntry* entry);
static void DeregisterPairingService(ShipMdnsObject* self);
static bool SupportsPairing(ShipMdnsObject* self);
static void MdnsQueryPairingServices(Mdns* mdns);

static const ShipMdnsInterface mdns_methods = {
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

static EebusError MdnsConstruct(
    Mdns* self,
    const char* ski,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    OnMdnsEntriesFoundCallback cb,
    void* ctx
);

EebusError MdnsConstruct(
    Mdns* self,
    const char* ski,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    OnMdnsEntriesFoundCallback cb,
    void* ctx
) {
  // Override "virtual functions table"
  SHIP_MDNS_INTERFACE(self) = &mdns_methods;

  self->cancel              = false;
  self->ski                 = StringCopy(ski);
  self->on_entries_found_cb = cb;
  self->context             = ctx;
  self->device_info         = EebusDeviceInfoCopy(device_info);
  self->service_name        = StringCopy(service_name);
  self->port                = port;
  self->autoaccept          = false;
  self->found_entries       = VectorCreateWithDeallocator(MdnsEntryDeallocator);
  self->thread              = NULL;
  self->semaphore           = xSemaphoreCreateBinary();
  self->service_registered  = false;

  self->pairing_mutex               = xSemaphoreCreateMutex();
  self->on_pairing_entries_found_cb = NULL;
  self->pairing_context             = NULL;
  self->pairing_service_registered  = false;
  if ((self->semaphore == NULL) || (self->pairing_mutex == NULL)) {
    return kEebusErrorMemoryAllocate;
  }

  return kEebusErrorOk;
}

ShipMdnsObject* ShipMdnsCreate(
    const char* ski,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    OnMdnsEntriesFoundCallback cb,
    void* ctx
) {
  Mdns* const mdns = (Mdns*)EEBUS_MALLOC(sizeof(Mdns));
  if (mdns == NULL) {
    return NULL;
  }

  const EebusError err = MdnsConstruct(mdns, ski, device_info, service_name, port, cb, ctx);

  if (err != kEebusErrorOk) {
    MdnsDelete(SHIP_MDNS_OBJECT(mdns));
    return NULL;
  }

  return SHIP_MDNS_OBJECT(mdns);
}

void Destruct(ShipMdnsObject* self) {
  Mdns* const mdns = MDNS(self);

  DeregisterPairingService(self);

  SHIP_MDNS_STOP(self);

  if (mdns->pairing_mutex != NULL) {
    vSemaphoreDelete(mdns->pairing_mutex);
    mdns->pairing_mutex = NULL;
  }

  if (mdns->found_entries != NULL) {
    VectorFreeElements(mdns->found_entries);
    VectorDestruct(mdns->found_entries);
    EEBUS_FREE(mdns->found_entries);
    mdns->found_entries = NULL;
  }

  if (mdns->semaphore != NULL) {
    vSemaphoreDelete(mdns->semaphore);
    mdns->semaphore = NULL;
  }

  EebusDeviceInfoDelete(mdns->device_info);
  mdns->device_info = NULL;

  StringDelete((char*)mdns->ski);
  mdns->ski = NULL;

  StringDelete((char*)mdns->service_name);
  mdns->service_name = NULL;
}

MdnsEntry* MdnsEntryCreateWithMdnsResult(mdns_result_t* result) {
  if (result == NULL) {
    return NULL;
  }

  MdnsEntry* entry = MdnsEntryCreate(result->instance_name, result->hostname, 0);
  if (entry == NULL) {
    return NULL;
  }

  const char* const host_local = StringFmtSprintf("%s.local.", result->hostname);
  MdnsEntrySetHost(entry, host_local);
  StringDelete((char*)host_local);
  MdnsEntrySetPort(entry, result->port);

  MdnsEntryTxtRecordState txt_state = {0};

  for (size_t i = 0; i < result->txt_count; i++) {
    const char* key   = result->txt[i].key;
    const char* value = result->txt[i].value;

    // ESP mDNS represents key-only TXT items with a NULL value.
    if (value == NULL) {
      continue;
    }

    const EebusError err = MdnsEntryTxtRecordAdd(&txt_state, key, strlen(key), value, strlen(value));
    if (err == kEebusErrorMemoryAllocate) {
      // Reject the result as a whole
      MdnsEntryTxtRecordDiscard(&txt_state);
      MdnsEntryDelete(entry);
      return NULL;
    }

    if (err != kEebusErrorOk) {
      MDNS_DEBUG_PRINTF("MdnsEntryTxtRecordAdd() failed: %d, key = %s, value = %s\n", err, key, value);
    }
  }

  MdnsEntryTxtRecordCommit(entry, &txt_state);

  return entry;
}

static void MdnsNotifyFoundEntries(Mdns* mdns) {
  const size_t found_count = VectorGetSize(mdns->found_entries);
  Vector* const copy       = VectorCreateWithDeallocator(MdnsEntryDeallocator);

  for (size_t i = 0; i < found_count; ++i) {
    MdnsEntry* const entry = (MdnsEntry*)VectorGetElement(mdns->found_entries, i);
    if (entry != NULL) {
      VectorPushBack(copy, MdnsEntryCopy(entry));
    }
  }

  mdns->on_entries_found_cb(copy, mdns->context);
}

void MdnsProcessSearchResult(Mdns* mdns, mdns_result_t* results) {
  if (results == NULL) {
    MDNS_DEBUG_PRINTF("mDNS query returned no results\n");
    return;
  }

  mdns_result_t* r = results;
  while (r) {
    MdnsEntry* const entry = MdnsEntryCreateWithMdnsResult(r);
    if (entry == NULL) {
      // Skip this result only: the others are still processed and the results are freed below
      MDNS_DEBUG_PRINTF("Failed to create mDNS entry\n");
    } else {
      if (MdnsEntryIsValid(entry) && (strcmp(entry->ski, mdns->ski) != 0)) {
        MDNS_DEBUG_PRINTF("Added entry: %s, ski: %s\n", entry->name, entry->ski);
        VectorPushBack(mdns->found_entries, entry);
      } else {
        MDNS_DEBUG_PRINTF("Ignored entry: %s, ski: %s\n", entry->name, entry->ski);
        MdnsEntryDelete(entry);
      }
    }

    r = r->next;
  }

  mdns_query_results_free(results);
  MdnsNotifyFoundEntries(mdns);
}

uint32_t GetUpdateIntervalMs(void) {
  uint8_t update_interval
      = kMdnsBrowseIntervalMinSeconds + rand() % (kMdnsBrowseIntervalMaxSeconds - kMdnsBrowseIntervalMinSeconds);

  return update_interval * 1000;
}

EebusError StartPairingBrowse(ShipMdnsObject* self, OnShipPairingEntriesFoundCallback cb, void* ctx) {
  Mdns* const mdns = MDNS(self);

  xSemaphoreTake(mdns->pairing_mutex, portMAX_DELAY);
  mdns->on_pairing_entries_found_cb = cb;
  mdns->pairing_context             = ctx;
  xSemaphoreGive(mdns->pairing_mutex);

  return kEebusErrorOk;
}

void StopPairingBrowse(ShipMdnsObject* self) {
  Mdns* const mdns = MDNS(self);

  // A callback already snapshotted by the browser may still run after this returns.
  xSemaphoreTake(mdns->pairing_mutex, portMAX_DELAY);
  mdns->on_pairing_entries_found_cb = NULL;
  mdns->pairing_context             = NULL;
  xSemaphoreGive(mdns->pairing_mutex);
}

EebusError RegisterPairingService(ShipMdnsObject* self, const ShipPairingEntry* entry) {
  Mdns* const mdns = MDNS(self);

  if (entry == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  // Section 5.5: a corrected request replaces the previous announcement, which
  // has to be withdrawn first so that a goodbye is sent for it.
  DeregisterPairingService(self);

  const size_t txt_count = ShipPairingEntryGetTxtPairCount();

  mdns_txt_item_t txt_data[SHIP_PAIRING_TXT_PAIR_COUNT];
  if (txt_count > ARRAY_SIZE(txt_data)) {
    return kEebusErrorInputSize;
  }

  for (size_t i = 0; i < txt_count; ++i) {
    const char* const key   = ShipPairingEntryGetTxtKey(i);
    const char* const value = ShipPairingEntryGetTxtValue(entry, i);
    if ((key == NULL) || (value == NULL)) {
      MDNS_DEBUG_PRINTF("shippairing TXT record is incomplete, not announcing\n");
      return kEebusErrorInput;
    }

    txt_data[i].key   = key;
    txt_data[i].value = value;
  }

  const esp_err_t err = mdns_service_add(
      ShipPairingEntryGetName(entry),
      kShipPairingServiceType,
      kShipPairingServiceProtocol,
      kShipPairingUnusedPort,
      txt_data,
      txt_count
  );

  if (err != ESP_OK) {
    MDNS_DEBUG_PRINTF("mdns_service_add() for shippairing failed: %d\n", err);
    return kEebusErrorInit;
  }

  mdns->pairing_service_registered = true;

  return kEebusErrorOk;
}

void DeregisterPairingService(ShipMdnsObject* self) {
  Mdns* const mdns = MDNS(self);

  if (!mdns->pairing_service_registered) {
    return;
  }

  // Removing the service is what sends the goodbye (section 5.5).
  const esp_err_t err = mdns_service_remove(kShipPairingServiceType, kShipPairingServiceProtocol);
  if (err != ESP_OK) {
    MDNS_DEBUG_PRINTF("mdns_service_remove() for shippairing failed: %d\n", err);
  }

  mdns->pairing_service_registered = false;
}

/**
 * @brief Builds a shippairing entry from one query result
 */
static ShipPairingEntry* ShipPairingEntryCreateWithMdnsResult(const mdns_result_t* result) {
  ShipPairingEntry* const entry = ShipPairingEntryCreate(result->instance_name, SHIP_PAIRING_DOMAIN, 0);
  if (entry == NULL) {
    return NULL;
  }

  // Section 5.3: the host name and port of a shippairing instance are not to be
  // used, so they are not read out of the result.
  for (size_t i = 0; i < result->txt_count; ++i) {
    const char* const key   = result->txt[i].key;
    const char* const value = result->txt[i].value;

    // Section 5.4 requires "txtvers" to be the first key of the record. The
    // responder hands the keys over already parsed, in the order they arrived.
    if (i == 0) {
      entry->txtvers_is_first = (strcmp(key, "txtvers") == 0);
    }

    if (value == NULL) {
      continue;
    }

    // A key outside table 1 is ignored, as the specification requires.
    (void)ShipPairingEntrySetValue(entry, key, strlen(key), value, strlen(value));
  }

  return entry;
}

/**
 * @brief Runs one query for shippairing service instances
 *
 * Issued from the same loop as the SHIP query, one at a time. Neither
 * specification asks for discovery to be prompt, so taking turns costs
 * nothing that matters.
 */
void MdnsQueryPairingServices(Mdns* mdns) {
  xSemaphoreTake(mdns->pairing_mutex, portMAX_DELAY);
  const bool enabled = (mdns->on_pairing_entries_found_cb != NULL);
  xSemaphoreGive(mdns->pairing_mutex);
  if (!enabled) {
    return;
  }

  mdns_result_t* results = NULL;
  const esp_err_t err    = mdns_query_ptr(
      kShipPairingServiceType,
      kShipPairingServiceProtocol,
      kMdnsQueryTimeoutMs,
      kMdnsQueryMaxResults,
      &results
  );

  if (err != ESP_OK) {
    MDNS_DEBUG_PRINTF("mdns_query_ptr() for shippairing failed: %d\n", err);
    return;
  }

  if (results == NULL) {
    return;
  }

  Vector* const found = VectorCreateWithDeallocator(ShipPairingEntryDeallocator);
  if (found == NULL) {
    mdns_query_results_free(results);
    return;
  }

  for (const mdns_result_t* r = results; r != NULL; r = r->next) {
    ShipPairingEntry* const entry = ShipPairingEntryCreateWithMdnsResult(r);
    if (entry != NULL) {
      VectorPushBack(found, entry);
    }
  }

  mdns_query_results_free(results);

  // Recheck after the blocking query and keep the callback/context pair consistent.
  xSemaphoreTake(mdns->pairing_mutex, portMAX_DELAY);
  const OnShipPairingEntriesFoundCallback cb = mdns->on_pairing_entries_found_cb;
  void* const ctx                            = mdns->pairing_context;
  xSemaphoreGive(mdns->pairing_mutex);

  // Whether a request is valid, addressed here and genuine is decided by the
  // evaluator, which is the only thing holding the secret.
  if ((cb != NULL) && (VectorGetSize(found) > 0)) {
    cb(found, ctx);
  } else {
    VectorFreeElements(found);
    VectorDestruct(found);
    EEBUS_FREE(found);
  }
}

void* MdnsBrowserLoop(void* parameters) {
  Mdns* const mdns = (Mdns*)parameters;

  while (!mdns->cancel) {
    VectorFreeElements(mdns->found_entries);
    VectorClear(mdns->found_entries);

    mdns_result_t* results = NULL;
    const esp_err_t err
        = mdns_query_ptr(kShipServiceType, kShipServiceProtocol, kMdnsQueryTimeoutMs, kMdnsQueryMaxResults, &results);

    if (err == ESP_OK) {
      MdnsProcessSearchResult(mdns, results);
    } else {
      MDNS_DEBUG_PRINTF("mdns_query_ptr() failed: %d\n", err);
    }

    if (!mdns->cancel) {
      MdnsQueryPairingServices(mdns);
    }

    if (!mdns->cancel) {
      const TickType_t timeout = pdMS_TO_TICKS(GetUpdateIntervalMs());
      xSemaphoreTake(mdns->semaphore, timeout);
    }
  }

  return NULL;
}

EebusError RegisterService(ShipMdnsObject* self) {
  Mdns* const mdns = MDNS(self);

  const char* register_str = mdns->autoaccept ? "true" : "false";

  // Structure with TXT records
  mdns_txt_item_t service_txt_data[] = {
      { "txtvers",         kShipServiceTxtVer},
      {      "id", mdns->device_info->ship_id},
      {    "path",           kShipServicePath},
      {     "ski",                  mdns->ski},
      {"register",               register_str},
      {   "brand",   mdns->device_info->brand},
      {    "type",    mdns->device_info->type},
      {   "model",   mdns->device_info->model},
  };

  // Initialize service
  const esp_err_t err = mdns_service_add(
      mdns->service_name,
      kShipServiceType,
      kShipServiceProtocol,
      mdns->port,
      service_txt_data,
      ARRAY_SIZE(service_txt_data)
  );

  if (err != ESP_OK) {
    MDNS_DEBUG_PRINTF("mdns_service_add() failed: %d\n", err);
    return kEebusErrorInit;
  }

  mdns->service_registered = true;
  return kEebusErrorOk;
}

static esp_netif_t* MdnsGetEspNetif(Mdns* self) {
  UNUSED(self);

  // Locate the active netif. Try WiFi STA first (original assumption),
  // then fall back to the default Ethernet interface (ETH_DEF) which is
  // what the W5500 SPI Ethernet driver registers. If neither key matches
  // (custom netif keys), walk all registered netifs for the first UP one.
  static const char* const kNetifKeys[] = {
      "WIFI_STA_DEF",  // WiFi station
      "ETH_DEF",       // SPI / RMII Ethernet (W5500 / LAN87xx / ...)
  };

  esp_netif_t* netif = NULL;
  for (size_t i = 0; i < ARRAY_SIZE(kNetifKeys); i++) {
    netif = esp_netif_get_handle_from_ifkey(kNetifKeys[i]);
    if (netif != NULL) {
      return netif;
    }
  }

  // Last resort: walk the netif list for any UP interface.
  netif = NULL;
  while ((netif = esp_netif_next_unsafe(netif)) != NULL) {
    if (esp_netif_is_netif_up(netif)) {
      return netif;
    }
  }

  return netif;
}

EebusError Start(ShipMdnsObject* self) {
  Mdns* const mdns = MDNS(self);

  mdns->cancel = false;

  // mdns_init() may return ESP_ERR_INVALID_STATE when the host framework has
  // already initialized mDNS — that is fine, reuse it.
  esp_err_t err = mdns_init();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    MDNS_DEBUG_PRINTF("mdns_init() failed: %d\n", err);
    return kEebusErrorInit;
  }

  esp_netif_t* netif = MdnsGetEspNetif(mdns);
  if (netif == NULL) {
    MDNS_DEBUG_PRINTF("No suitable netif found (WIFI_STA_DEF, ETH_DEF, any UP)\n");
    return kEebusErrorInit;
  }

  const char* host_name = NULL;

  err = esp_netif_get_hostname(netif, &host_name);
  if ((err != ESP_OK) || (StringIsEmpty(host_name))) {
    MDNS_DEBUG_PRINTF("esp_netif_get_hostname() failed\n");
    return kEebusErrorInit;
  }

  mdns_hostname_set(host_name);

  EebusError ret = RegisterService(self);
  if (ret != kEebusErrorOk) {
    MDNS_DEBUG_PRINTF("RegisterService() returned error %d\n", ret);
    return ret;
  }

  mdns->thread = EebusThreadCreate(MdnsBrowserLoop, mdns, 4096, "MdnsBrowse");
  if (mdns->thread == NULL) {
    MDNS_DEBUG_PRINTF("EebusThreadCreate() failed\n");
    DeregisterService(self);
    return kEebusErrorThread;
  }

  return kEebusErrorOk;
}

void DeregisterService(ShipMdnsObject* self) {
  Mdns* const mdns = MDNS(self);

  mdns->cancel = true;

  if (mdns->thread != NULL) {
    xSemaphoreGive(mdns->semaphore);
    EEBUS_THREAD_JOIN(mdns->thread);
    EebusThreadDelete(mdns->thread);
    mdns->thread = NULL;
  }

  if (mdns->service_registered) {
    const esp_err_t err
        = mdns_service_remove_for_host(mdns->service_name, kShipServiceType, kShipServiceProtocol, NULL);
    if (err != ESP_OK && err != ESP_ERR_NOT_FOUND) {
      MDNS_DEBUG_PRINTF("mdns_service_remove_for_host() failed: %d\n", err);
    }
    mdns->service_registered = false;
  }
}

void Stop(ShipMdnsObject* self) {
  DeregisterService(self);
}

void SetAutoaccept(ShipMdnsObject* self, bool autoaccept) {
  Mdns* const mdns = MDNS(self);
  mdns->autoaccept = autoaccept;
}

bool SupportsPairing(ShipMdnsObject* self) {
  UNUSED(self);
  return true;
}
