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
 * @brief One service instance of a browse cycle, collected from the PTR, SRV, TXT and A records of the DNS-SD
 *        responses, see mdns_dns.h
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_SERVICE_H_
#define SRC_SHIP_MDNS_MDNS_DNS_SERVICE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/** Size of MdnsDnsService::instance_name: an instance name is a single label, with its NUL */
#define MDNS_DNS_INSTANCE_NAME_SIZE (MDNS_DNS_MAX_LABEL_LEN + 1u)

/** Longest TXT record that a service takes over: far above a SHIP record, it only bounds what the network can make us
 * keep */
#define MDNS_DNS_MAX_TXT_SIZE 1024u

typedef struct MdnsDnsService MdnsDnsService;

struct MdnsDnsService {
  char instance_name[MDNS_DNS_INSTANCE_NAME_SIZE];
  char* host; /**< NUL terminated host name of the SRV record, owned, NULL until has_srv */
  uint16_t port;
  uint8_t* txt; /**< Data of the TXT record, owned, NULL until has_txt */
  uint16_t txt_len;
  bool has_srv;
  bool has_txt;
  uint8_t ip[4]; /**< IPv4 address of `host` from an A record, if has_ip */
  bool has_ip;
  bool is_updated; /**< A record changed the service since MdnsDnsServiceTakeUpdate() */
};

/**
 * @brief Constructs a service that only knows its instance name
 * @param self Service
 * @param instance_name Instance name, 1 to MDNS_DNS_INSTANCE_NAME_SIZE - 1 bytes
 * @return false on an invalid name, then the service has default values and no instance name
 */
bool MdnsDnsServiceConstruct(MdnsDnsService* self, MdnsDnsLabel instance_name);

/**
 * @brief Allocates and constructs a service that only knows its instance name
 * @param instance_name Instance name, 1 to MDNS_DNS_INSTANCE_NAME_SIZE - 1 bytes
 * @return The service, or NULL on an invalid name or if it could not be allocated
 */
MdnsDnsService* MdnsDnsServiceCreate(MdnsDnsLabel instance_name);

/**
 * @brief Destructs the service: frees the host and the TXT data it owns
 * @param self Service
 */
void MdnsDnsServiceDestruct(MdnsDnsService* self);

/**
 * @brief Destructs and frees the service
 * @param self Service, NULL is ignored
 */
void MdnsDnsServiceDelete(MdnsDnsService* self);

/**
 * @brief Takes over the SRV record: where the service is served. The host is stored in a string of exactly its size.
 *        A record that repeats what the service has changes nothing. A malformed host name is ignored, and the stored
 *        one is kept, as is the stored one if no memory is left. A different host drops the address, as it is that of
 *        the former host: the service is not complete until the A record of the new one is set.
 * @param self Service
 * @param host Target host name of the record
 * @param port Port of the record
 */
void MdnsDnsServiceSetSrv(MdnsDnsService* self, const MdnsDnsName* host, uint16_t port);

/**
 * @brief Takes over the TXT record, in a buffer of exactly its size. A record that repeats what the service has
 *        changes nothing. An empty record, one longer than MDNS_DNS_MAX_TXT_SIZE and one that cannot be allocated are
 *        ignored, and the stored one is kept.
 * @param self Service
 * @param txt Record data
 * @param txt_len Length of the data
 */
void MdnsDnsServiceSetTxt(MdnsDnsService* self, const uint8_t* txt, size_t txt_len);

/**
 * @brief Takes over the IPv4 address of the host of the service. An address that repeats what the service has changes
 *        nothing.
 * @param self Service
 * @param ip Address
 */
void MdnsDnsServiceSetAddress(MdnsDnsService* self, const uint8_t ip[4]);

/**
 * @brief Tells if the service has something new to report: its SRV and TXT are known, and a record changed it since
 *        the last call. Takes the news: the next call tells nothing until another record changes the service.
 * @param self Service
 * @return true if there is news
 */
bool MdnsDnsServiceTakeUpdate(MdnsDnsService* self);

/**
 * @brief Checks if the SRV record of the service pointed at the host with this name
 * @param self Service
 * @param name Host name, e.g. the owner of an A record
 * @return true if the service has its SRV and the host is @p name
 */
bool MdnsDnsServiceHasHost(const MdnsDnsService* self, const MdnsDnsName* name);

/**
 * @brief Checks if there is nothing left to ask about the service
 * @param self Service
 * @return true if it has its SRV, TXT and address
 */
bool MdnsDnsServiceIsComplete(const MdnsDnsService* self);

#ifdef __cplusplus
}

#endif  // __cplusplus

#endif  // SRC_SHIP_MDNS_MDNS_DNS_SERVICE_H_
