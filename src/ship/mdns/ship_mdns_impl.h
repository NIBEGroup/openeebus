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
 * @brief What the ShipMdns abstraction (ship_mdns.c) and its platform implementation (ship_mdns_impl_*.c) share.
 *
 * ShipMdns implements ShipMdnsInterface for the SHIP node: it owns the service data and the list of found entries.
 * The implementation (ShipMdnsImplObject) announces the service and browses the network. It reports what it finds
 * through the functions below, which it MUST call from its browse thread only.
 */

#ifndef SRC_SHIP_MDNS_SHIP_MDNS_IMPL_H_
#define SRC_SHIP_MDNS_SHIP_MDNS_IMPL_H_

#include <stdbool.h>

#include "src/common/eebus_device_info.h"
#include "src/common/eebus_malloc.h"
#include "src/ship/api/mdns_entry.h"
#include "src/ship/api/ship_mdns_impl_interface.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

typedef struct ShipMdns ShipMdns;

/**
 * What ShipMdnsAddEntry() did with an entry
 */
typedef enum ShipMdnsAddResult {
  kShipMdnsAddResultAdded,   /**< New entry */
  kShipMdnsAddResultUpdated, /**< Known SKI: only the host and the port were updated */
  kShipMdnsAddResultDropped, /**< Invalid entry or the entry of the local service */
} ShipMdnsAddResult;

/**
 * Data of the local service to announce
 */
typedef struct ShipMdnsServiceInfo {
  const char* ski;
  const EebusDeviceInfo* device_info;
  const char* service_name;
  uint16_t port;
} ShipMdnsServiceInfo;

/**
 * One key=value pair of the TXT record of the local service
 */
typedef struct ShipMdnsTxtItem {
  const char* key;
  const char* value;
} ShipMdnsTxtItem;

/**
 * The shippairing instance to announce. ShipMdns owns it, see SHIP_MDNS_IMPL_REGISTER_PAIRING_SERVICE
 */
struct ShipMdnsPairingService {
  const char* instance_name;
  uint16_t port;              /**< Unused, must never be connected to */
  uint32_t ttl_seconds;       /**< TTL of the DNS records */
  const ShipMdnsTxtItem* txt; /**< TXT record in the order of the specification, ends with an item whose key is NULL */
};

/**
 * @brief Creates the platform implementation. Defined by the one ship_mdns_impl_*.c that is built.
 * @param mdns Owning abstraction. It outlives the implementation.
 * @return The implementation, or NULL if it could not be created
 */
ShipMdnsImplObject* ShipMdnsImplCreate(ShipMdns* mdns);

static inline void ShipMdnsImplDelete(ShipMdnsImplObject* impl) {
  if (impl != NULL) {
    SHIP_MDNS_IMPL_DESTRUCT(impl);
    EEBUS_FREE(impl);
  }
}

/**
 * @brief Gets the data of the local service
 * @param mdns Abstraction
 * @return Service data, valid as long as @p mdns exists
 */
const ShipMdnsServiceInfo* ShipMdnsGetServiceInfo(const ShipMdns* mdns);

/**
 * @brief Gets the SHIP TXT record of the local service. The "register" item follows the autoaccept setting, so read
 *        the values whenever the record is built.
 * @param mdns Abstraction
 * @return Items ending with one whose key is NULL, valid as long as @p mdns exists
 */
const ShipMdnsTxtItem* ShipMdnsGetTxtItems(const ShipMdns* mdns);

/**
 * @brief Drops all found entries. Starts a browse cycle that rebuilds the list.
 * @param mdns Abstraction
 */
void ShipMdnsResetEntries(ShipMdns* mdns);

/**
 * @brief Adds an entry found by the browse. An invalid entry and the entry of the local service are dropped. An
 *        entry with the SKI of a known one only updates its host and port. Does not notify.
 * @param mdns Abstraction
 * @param entry Found entry, owned by @p mdns from now on whatever the result: it is stored or deleted
 * @return What was done with the entry
 */
ShipMdnsAddResult ShipMdnsAddEntry(ShipMdns* mdns, MdnsEntry* entry);

/**
 * @brief Removes the entry with the given name, e.g. when its service disappeared. Does not notify.
 * @param mdns Abstraction
 * @param name Name of the entry, see MdnsEntry::name
 * @return true if an entry was removed
 */
bool ShipMdnsRemoveEntry(ShipMdns* mdns, const char* name);

/**
 * @brief Gives a copy of the found entries to the callback of the abstraction. Does nothing after Stop().
 * @param mdns Abstraction
 */
void ShipMdnsNotifyEntries(ShipMdns* mdns);

/**
 * @brief Tells whether a pairing browse is wanted, so that the implementation looks for shippairing instances
 * @param mdns Abstraction
 * @return true between StartPairingBrowse() and StopPairingBrowse()
 */
bool ShipMdnsIsPairingBrowseOn(const ShipMdns* mdns);

/**
 * @brief Drops all found shippairing requests. Starts a browse cycle that rebuilds the list.
 * @param mdns Abstraction
 */
void ShipMdnsResetPairingEntries(ShipMdns* mdns);

/**
 * @brief Adds a shippairing instance found by the browse, from its TXT record. Does not notify.
 * @details A record that cannot be parsed is dropped. An instance with the name of a known one replaces it. Whether
 *          the request is valid and meant for this node is for the receiver of the notification to decide.
 * @param mdns Abstraction
 * @param instance_name Name of the instance
 * @param txt TXT record in the wire format
 * @param txt_size Size of @p txt
 * @return What was done with the instance
 */
ShipMdnsAddResult
ShipMdnsAddPairingEntry(ShipMdns* mdns, const char* instance_name, const char* txt, uint16_t txt_size);

/**
 * @brief Gives a copy of the found shippairing requests to the callback of the pairing browse. Does nothing after
 *        Stop(), without a pairing browse or without requests.
 * @param mdns Abstraction
 */
void ShipMdnsNotifyPairingEntries(ShipMdns* mdns);

#ifdef __cplusplus
}

#endif  // __cplusplus

#endif  // SRC_SHIP_MDNS_SHIP_MDNS_IMPL_H_
