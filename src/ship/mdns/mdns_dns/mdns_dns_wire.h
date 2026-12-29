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
 * @brief DNS wire format constants shared by the files of the mDNS DNS layer (RFC 1035, RFC 6762)
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_WIRE_H_
#define SRC_SHIP_MDNS_MDNS_DNS_WIRE_H_

/** @brief Size of the DNS message header in bytes: ID, flags and the four record counts */
#define DNS_HDR_SIZE 12u

/** @brief Flags of a standard query: QR bit clear, opcode 0 and no other flag set */
#define DNS_FLAGS_QUERY 0x0000u

/** @brief The QR bit (1 = response) in the first byte of the flags, i.e. byte 2 of the message */
#define DNS_FLAGS_QR_RESPONSE 0x80u

/** @brief The class "Internet", the only class that mDNS uses */
#define DNS_CLASS_IN 0x0001u

/** @brief The cache-flush bit in the class of a record (RFC 6762 section 10.2), masked out before comparing */
#define DNS_CLASS_FLUSH 0x8000u

/** @brief The class of a record that only this host answers for: IN with the cache-flush bit set */
#define DNS_CLASS_IN_FLUSH (DNS_CLASS_IN | DNS_CLASS_FLUSH)

/** @brief Size of the fields behind the name of a question: QTYPE and QCLASS */
#define DNS_QUESTION_FIXED_SIZE 4u

/** @brief Size of the fields behind the name of a record: TYPE, CLASS, TTL and RDLENGTH */
#define DNS_RR_FIXED_SIZE 10u

/** @brief Offset of the port in the data of an SRV record: after the priority and the weight */
#define DNS_SRV_PORT_OFFSET 4u

/** @brief Offset of the target host name in the data of an SRV record: after the priority, the weight and the port */
#define DNS_SRV_TARGET_OFFSET 6u

#endif  // SRC_SHIP_MDNS_MDNS_DNS_WIRE_H_
