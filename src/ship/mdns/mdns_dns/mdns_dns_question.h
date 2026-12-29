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
 * @brief The questions of an mDNS query packet, for a responder that announces a service itself
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_QUESTION_H_
#define SRC_SHIP_MDNS_MDNS_DNS_QUESTION_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Checks if a query packet asks for a service instance that this device announces
 *
 * It does: a PTR (or ANY) question for the service name, or an SRV, TXT (or ANY) question for the instance name. A
 * response, a packet that is not a standard query and a packet that is malformed before such a question ask for
 * nothing. The questions are read in order and the first one that asks for it decides, so what follows it is not looked
 * at. Known answers in the packet are not looked at either.
 *
 * @param msg Packet
 * @param msg_len Packet length
 * @param service_name Dotted service name, e.g. "_shippairing._tcp.local"
 * @param instance_name Label of the instance, e.g. "Demo (2)", compared as it is, ignoring the case of ASCII letters
 * @return true if a question asks for the service or the instance
 */
bool MdnsDnsQueryAsksForService(
    const uint8_t* msg,
    size_t msg_len,
    const char* service_name,
    const char* instance_name
);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SHIP_MDNS_MDNS_DNS_QUESTION_H_
