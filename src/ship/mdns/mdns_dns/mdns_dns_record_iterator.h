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
 * @brief The records of a DNS-SD response packet: an iterator over the PTR, SRV, TXT and A records
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_RECORD_ITERATOR_H_
#define SRC_SHIP_MDNS_MDNS_DNS_RECORD_ITERATOR_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/* A single mDNS response packet bundles the PTR answer plus SRV/TXT
 * additional records for every matching service on the network (RFC 6763
 * §12.1 recommends exactly this, to save round trips) - so this must be
 * large enough for a busy network's worth of _ship._tcp services, not just
 * one. 512 was too small: verified via JTAG against a real macOS
 * mDNSResponder reply for 20 registered _ship._tcp services - its DNS
 * header reported ANCOUNT=20, ARCOUNT=12 (32 resource records) while this
 * buffer only received/kept the first 512 bytes, truncating most of the
 * additional (SRV/TXT) records before parsing ever saw them. */
#define MDNS_DNS_RX_BUF_SIZE 4096u

/** The types of the records that the iterator reports. The value of each is its DNS TYPE number (RFC 1035, RFC 2782).
 */
typedef enum MdnsDnsRecordType {
  kMdnsDnsRecordA   = 1,  /**< The host named by owner has the IPv4 address in data (4 bytes) */
  kMdnsDnsRecordPtr = 12, /**< The _ship._tcp instance in target exists */
  kMdnsDnsRecordTxt = 16, /**< The TXT record of the instance named by owner is in data */
  kMdnsDnsRecordSrv = 33, /**< The instance named by owner is served at target and port */
} MdnsDnsRecordType;

/**
 * One record of a response packet. Its names and its data point into the packet.
 */
typedef struct MdnsDnsRecord {
  MdnsDnsRecordType type;
  MdnsDnsName owner;   /**< The name of the record */
  MdnsDnsName target;  /**< PTR: the instance, SRV: the host. Not set for the other types. */
  uint16_t port;       /**< SRV only */
  const uint8_t* data; /**< TXT: the record data, A: the address */
  size_t data_len;
} MdnsDnsRecord;

/**
 * Iterator over the PTR, SRV, TXT and A records of the IN class of a response packet, in the order of the packet. It
 * keeps no state apart from its position and allocates nothing: collecting the records of a browse cycle is up to the
 * caller. Use it like this:
 *
 *   MdnsDnsRecordIterator it;
 *   MdnsDnsRecordIteratorConstruct(&it, msg, msg_len);
 *   for (; !MdnsDnsRecordIteratorIsDone(&it); MdnsDnsRecordIteratorNext(&it)) {
 *     const MdnsDnsRecord* const record = MdnsDnsRecordIteratorGet(&it);
 *     ...
 *   }
 */
typedef struct MdnsDnsRecordIterator MdnsDnsRecordIterator;

struct MdnsDnsRecordIterator {
  const uint8_t* msg;
  size_t msg_len;
  size_t pos;           /**< Where the record after the current one starts */
  size_t remaining;     /**< Records the header counts that are left after the current one */
  bool is_done;         /**< There is no current record */
  MdnsDnsRecord record; /**< The current record */
};

/**
 * @brief Constructs the iterator and moves it to the first record. A packet that is not a response, or is malformed
 *        before its records, has none.
 * @param[out] self Iterator
 * @param msg Packet
 * @param msg_len Packet length
 */
void MdnsDnsRecordIteratorConstruct(MdnsDnsRecordIterator* self, const uint8_t* msg, size_t msg_len);

/**
 * @brief Moves to the next record of a supported type. Records of other classes and types, and records that are too
 *        short for their type, are skipped. A malformed record ends the walk. Does nothing when the walk is done.
 * @param self Iterator
 */
void MdnsDnsRecordIteratorNext(MdnsDnsRecordIterator* self);

/**
 * @brief Gets the current record, which is valid until the next MdnsDnsRecordIteratorNext()
 * @param self Iterator
 * @return The record, or NULL if the walk is done
 */
const MdnsDnsRecord* MdnsDnsRecordIteratorGet(const MdnsDnsRecordIterator* self);

/**
 * @brief Checks if there is no current record, because the walk reached the end of the packet or a malformed record
 * @param self Iterator
 * @return true if the walk is done
 */
bool MdnsDnsRecordIteratorIsDone(const MdnsDnsRecordIterator* self);

#ifdef __cplusplus
}

#endif  // __cplusplus

#endif  // SRC_SHIP_MDNS_MDNS_DNS_RECORD_ITERATOR_H_
