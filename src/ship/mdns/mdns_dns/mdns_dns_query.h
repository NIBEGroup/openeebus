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
 * @brief The queries of the mDNS browser: PTR, resolve and host address
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_QUERY_H_
#define SRC_SHIP_MDNS_MDNS_DNS_QUERY_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Builds the PTR query for _ship._tcp.local (the browse step).
 * @param[out] buf Receives the packet. NULL only measures: the result is the packet length and buf_size is ignored.
 * @param buf_size Size of buf
 * @return Packet length, or 0 if buf is too small
 */
size_t MdnsDnsBuildPtrQuery(uint8_t* buf, size_t buf_size);

/**
 * @brief Builds the ANY query for <instance_name>._ship._tcp.local (the resolve step, RFC 6763 section 4).
 * @param[out] buf Receives the packet. NULL only measures: the result is the packet length and buf_size is ignored.
 * @param buf_size Size of buf
 * @param instance_name Service instance name, 1 to MDNS_DNS_MAX_LABEL_LEN characters
 * @return Packet length, or 0 on an invalid or NULL name or a too small buf
 */
size_t MdnsDnsBuildResolveQuery(uint8_t* buf, size_t buf_size, const char* instance_name);

/**
 * @brief Builds the PTR query for any service type, e.g. "_shippairing._tcp.local" (the browse step).
 * @param buf Output buffer, NULL to only measure
 * @param buf_size Size of @p buf
 * @param service_name Service type as dotted text, without a trailing dot
 * @return Length of the packet, 0 if it does not fit into @p buf or the name is invalid
 */
size_t MdnsDnsBuildPtrQueryForService(uint8_t* buf, size_t buf_size, const char* service_name);

/**
 * @brief Builds the ANY query for <instance_name>.<service_name> (the resolve step) for any service type.
 * @param buf Output buffer, NULL to only measure
 * @param buf_size Size of @p buf
 * @param instance_name Instance name, one label
 * @param service_name Service type as dotted text, without a trailing dot
 * @return Length of the packet, 0 if it does not fit into @p buf or a name is invalid
 */
size_t
MdnsDnsBuildResolveQueryForService(uint8_t* buf, size_t buf_size, const char* instance_name, const char* service_name);

/**
 * @brief Builds the A query for a host name, e.g. the target of a SRV record.
 * @param[out] buf Receives the packet. NULL only measures: the result is the packet length and buf_size is ignored.
 * @param buf_size Size of buf
 * @param hostname Host name such as "myhost.local", the trailing dot is optional. It must not be NULL or empty, and
 *        none of its labels may be empty ("host..local", ".local") or longer than MDNS_DNS_MAX_LABEL_LEN.
 * @return Packet length, or 0 on an invalid name or a too small buf
 */
size_t MdnsDnsBuildHostAddressQuery(uint8_t* buf, size_t buf_size, const char* hostname);

#ifdef __cplusplus
}

#endif  // __cplusplus

#endif  // SRC_SHIP_MDNS_MDNS_DNS_QUERY_H_
