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
 * @brief SHIP mDNS implementation interface declarations
 */

#ifndef SRC_SHIP_API_SHIP_MDNS_IMPL_INTERFACE_H_
#define SRC_SHIP_API_SHIP_MDNS_IMPL_INTERFACE_H_

#include <stdbool.h>

#include "src/common/eebus_errors.h"
#include "src/ship/api/ship_mdns_interface.h"
#include "src/ship/api/ship_pairing_entry.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief SHIP mDNS Implementation Interface
 * (platform specific part of the SHIP mDNS bridge, "virtual functions table" declaration)
 */
typedef struct ShipMdnsImplInterface ShipMdnsImplInterface;

/**
 * @brief SHIP mDNS Implementation Object type definition
 * ("abstract class", has no members but only pointer to "virtual functions table")
 */
typedef struct ShipMdnsImplObject ShipMdnsImplObject;

/**
 * @brief The shippairing instance to announce, see ship_mdns_impl.h
 */
typedef struct ShipMdnsPairingService ShipMdnsPairingService;

/**
 * @brief ShipMdnsImpl Interface Structure
 */
struct ShipMdnsImplInterface {
  void (*destruct)(ShipMdnsImplObject* self);
  EebusError (*start)(ShipMdnsImplObject* self);
  void (*stop)(ShipMdnsImplObject* self);
  EebusError (*register_service)(ShipMdnsImplObject* self);
  void (*deregister_service)(ShipMdnsImplObject* self);
  EebusError (*start_pairing_browse)(ShipMdnsImplObject* self);
  void (*stop_pairing_browse)(ShipMdnsImplObject* self);
  EebusError (*register_pairing_service)(ShipMdnsImplObject* self, const ShipMdnsPairingService* service);
  void (*deregister_pairing_service)(ShipMdnsImplObject* self);
};

/**
 * @brief SHIP mDNS Implementation Object Structure
 */
struct ShipMdnsImplObject {
  const ShipMdnsImplInterface* interface_;
};

/**
 * @brief SHIP mDNS Implementation pointer typecast
 */
#define SHIP_MDNS_IMPL_OBJECT(obj) ((ShipMdnsImplObject*)(obj))

/**
 * @brief SHIP mDNS Implementation Interface class pointer typecast
 */
#define SHIP_MDNS_IMPL_INTERFACE(obj) (SHIP_MDNS_IMPL_OBJECT(obj)->interface_)

/**
 * @brief SHIP mDNS Implementation Destruct caller definition
 */
#define SHIP_MDNS_IMPL_DESTRUCT(obj) (SHIP_MDNS_IMPL_INTERFACE(obj)->destruct(obj))

/**
 * @brief SHIP mDNS Implementation Start caller definition
 */
#define SHIP_MDNS_IMPL_START(obj) (SHIP_MDNS_IMPL_INTERFACE(obj)->start(obj))

/**
 * @brief SHIP mDNS Implementation Stop caller definition
 */
#define SHIP_MDNS_IMPL_STOP(obj) (SHIP_MDNS_IMPL_INTERFACE(obj)->stop(obj))

/**
 * @brief SHIP mDNS Implementation Register Service caller definition
 */
#define SHIP_MDNS_IMPL_REGISTER_SERVICE(obj) (SHIP_MDNS_IMPL_INTERFACE(obj)->register_service(obj))

/**
 * @brief SHIP mDNS Implementation Deregister Service caller definition
 */
#define SHIP_MDNS_IMPL_DEREGISTER_SERVICE(obj) (SHIP_MDNS_IMPL_INTERFACE(obj)->deregister_service(obj))

/**
 * @brief SHIP mDNS Implementation Start Pairing Browse caller definition
 *
 * The browse reports through ShipMdnsAddPairingEntry() and ShipMdnsNotifyPairingEntries(), see ship_mdns_impl.h. It
 * looks for instances as long as ShipMdnsIsPairingBrowseOn() says so.
 */
#define SHIP_MDNS_IMPL_START_PAIRING_BROWSE(obj) (SHIP_MDNS_IMPL_INTERFACE(obj)->start_pairing_browse(obj))

/**
 * @brief SHIP mDNS Implementation Stop Pairing Browse caller definition
 */
#define SHIP_MDNS_IMPL_STOP_PAIRING_BROWSE(obj) (SHIP_MDNS_IMPL_INTERFACE(obj)->stop_pairing_browse(obj))

/**
 * @brief SHIP mDNS Implementation Register Pairing Service caller definition
 *
 * Announces the instance. The service stays valid until the deregistration has returned, and the implementation must
 * not read it afterwards. A failure leaves no instance announced.
 */
#define SHIP_MDNS_IMPL_REGISTER_PAIRING_SERVICE(obj, service) \
  (SHIP_MDNS_IMPL_INTERFACE(obj)->register_pairing_service(obj, service))

/**
 * @brief SHIP mDNS Implementation Deregister Pairing Service caller definition
 */
#define SHIP_MDNS_IMPL_DEREGISTER_PAIRING_SERVICE(obj) (SHIP_MDNS_IMPL_INTERFACE(obj)->deregister_pairing_service(obj))

#ifdef __cplusplus
}

#endif  // __cplusplus

#endif  // SRC_SHIP_API_SHIP_MDNS_IMPL_INTERFACE_H_
