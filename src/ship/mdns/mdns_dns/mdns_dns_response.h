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
 * @brief The response packet of an mDNS responder that announces a service: its PTR, SRV and TXT records and the
 *        address of its host
 *
 * It is the packet of an announcement or of an answer to a query (RFC 6762 sections 8.3 and 6). With a TTL of zero it
 * is the goodbye that tells the other hosts to drop the service from their caches at once instead of when its TTL runs
 * out (section 10.1).
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_RESPONSE_H_
#define SRC_SHIP_MDNS_MDNS_DNS_RESPONSE_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief The service to announce. The packet carries its PTR, SRV and TXT records and, if there is an address, the A
 *        record of its host.
 */
typedef struct MdnsDnsServiceResponse {
  const char* instance_name; /**< Label of the instance, e.g. "Demo (2)" */
  const char* service_name;  /**< Dotted name of the service, e.g. "_ship._tcp.local" */
  const char* host_name;     /**< Label of the host, without ".local" */
  uint16_t port;             /**< Port in the SRV record */
  const uint8_t* txt;        /**< TXT record: length prefixed strings. NULL or empty: no strings */
  size_t txt_len;            /**< Length of txt in bytes */
  const uint8_t* ip;         /**< IPv4 address of the host, 4 bytes. NULL: leave the A record out */
  uint32_t ttl_seconds;      /**< TTL of the PTR, SRV and TXT records. 0 withdraws the service */
  uint32_t host_ttl_seconds; /**< TTL of the A record */
} MdnsDnsServiceResponse;

/**
 * @brief Builds the response that announces the service, or withdraws it if its TTL is zero.
 * @param[out] buf Receives the packet. NULL only measures: the result is the packet length and buf_size is ignored.
 * @param buf_size Size of buf
 * @param response The service
 * @return Packet length, or 0 if buf is too small, an argument is NULL or a name is not valid
 */
size_t MdnsDnsBuildServiceResponse(uint8_t* buf, size_t buf_size, const MdnsDnsServiceResponse* response);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SHIP_MDNS_MDNS_DNS_RESPONSE_H_
