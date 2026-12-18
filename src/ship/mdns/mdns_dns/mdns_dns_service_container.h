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
 * @brief The services of one browse cycle: the PTR, SRV, TXT and A records that describe one instance may arrive in
 *        any order and in separate packets, so the parser (mdns_dns.h) merges them here
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_SERVICE_CONTAINER_H_
#define SRC_SHIP_MDNS_MDNS_DNS_SERVICE_CONTAINER_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/common/eebus_errors.h"
#include "src/common/vector.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_service.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/* Upper bound of the service instances tracked in one browse cycle. The services are allocated one by one, so nothing
 * is reserved for it: it only keeps a flood of spoofed PTR records from the network from using up the heap. Well above
 * a realistic number of simultaneous SHIP peers (a real macOS reply for 20 registered services was verified). */
#define MDNS_DNS_MAX_SERVICES 64u

typedef struct MdnsDnsServiceContainer MdnsDnsServiceContainer;

struct MdnsDnsServiceContainer {
  Vector items; /**< MdnsDnsService*, owned */
  size_t max_services;
  const char* service_name; /**< Dotted service type whose records are used, not owned, e.g. "_ship._tcp.local" */
  bool is_txt_only;         /**< A service is complete with its TXT record: host and address are not wanted */
};

/**
 * @brief Constructs an empty container
 * @param[out] self Container
 * @param max_services Upper bound of the number of services, see MDNS_DNS_MAX_SERVICES
 */
void MdnsDnsServiceContainerConstruct(MdnsDnsServiceContainer* self, size_t max_services);

/**
 * @brief Constructs an empty container for the instances of another service type
 * @param[out] self Container
 * @param max_services Upper bound of the number of services, see MDNS_DNS_MAX_SERVICES
 * @param service_name Dotted service type, e.g. "_shippairing._tcp.local". It must outlive the container.
 * @param is_txt_only Only the TXT record of an instance is wanted, so it is complete without SRV and address
 */
void MdnsDnsServiceContainerConstructForService(
    MdnsDnsServiceContainer* self,
    size_t max_services,
    const char* service_name,
    bool is_txt_only
);

/**
 * @brief Deletes all services and releases the container members
 * @param self Container
 */
void MdnsDnsServiceContainerDestruct(MdnsDnsServiceContainer* self);

/**
 * @brief Deletes all services, the container stays usable. Call it before every browse cycle.
 * @param self Container
 */
void MdnsDnsServiceContainerClear(MdnsDnsServiceContainer* self);

/**
 * @brief Adds a service that only knows its instance name. The container owns it.
 * @param self Container
 * @param instance_name Instance name, 1 to MDNS_DNS_INSTANCE_NAME_SIZE - 1 bytes
 * @return kEebusErrorOk, kEebusErrorInputArgument on an invalid name, kEebusErrorMemory if the container is full or
 *         kEebusErrorMemoryAllocate if the service could not be allocated
 */
EebusError MdnsDnsServiceContainerAdd(MdnsDnsServiceContainer* self, MdnsDnsLabel instance_name);

/**
 * @brief Finds the service with exactly this instance name: a name that is a prefix of a tracked one (Bonjour's
 *        "<name>" and "<name> (2)") does not match it
 * @param self Container
 * @param instance_name Instance name
 * @return The service, or NULL if there is none
 */
MdnsDnsService* MdnsDnsServiceContainerFind(const MdnsDnsServiceContainer* self, MdnsDnsLabel instance_name);

/**
 * @brief Gets the number of services
 * @param self Container
 */
size_t MdnsDnsServiceContainerGetSize(const MdnsDnsServiceContainer* self);

/**
 * @brief Gets a service, in the order they were added
 * @param self Container
 * @param index Index, less than the size
 * @return The service
 */
MdnsDnsService* MdnsDnsServiceContainerGet(const MdnsDnsServiceContainer* self, size_t index);

/**
 * @brief Merges the records of a response packet into the services by instance name. A PTR record adds a service,
 *        which is not tracked if the container is full or has no memory for it. The PTR, SRV and TXT of one instance
 *        may arrive in separate packets: pass every packet of a browse cycle. Packets that are not responses or are
 *        malformed are ignored.
 * @param self Container
 * @param msg Packet
 * @param msg_len Packet length
 */
void MdnsDnsServiceContainerParseResponse(MdnsDnsServiceContainer* self, const uint8_t* msg, size_t msg_len);

/**
 * @brief Checks if there is nothing left to wait for or to ask about
 * @param self Container
 * @return true if there is at least one service and each is complete
 */
bool MdnsDnsServiceContainerIsComplete(const MdnsDnsServiceContainer* self);

#ifdef __cplusplus
}

#endif  // __cplusplus

#endif  // SRC_SHIP_MDNS_MDNS_DNS_SERVICE_CONTAINER_H_
