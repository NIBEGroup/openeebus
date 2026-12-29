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
 * @brief The queries of the mDNS browser, see mdns_dns_query.h
 */

#include "src/ship/mdns/mdns_dns/mdns_dns_query.h"

#include <stdint.h>
#include <string.h>

#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_record_iterator.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_wire.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_writer.h"

#define DNS_TYPE_ANY 255u     // A type to ask for: no record has it
#define DNS_QUERY_ID 0x0000u  // Multicast queries use ID 0 (RFC 6762 section 18.1)

// Encoded "_ship._tcp.local"; the terminating NUL of the literal is the root label
static const char kShipTcpName[] = "\x05_ship\x04_tcp\x05local";

static size_t PutQueryHeader(uint8_t* buf, size_t buf_size, size_t pos, uint16_t qdcount) {
  pos = PutU16(buf, buf_size, pos, DNS_QUERY_ID);
  pos = PutU16(buf, buf_size, pos, DNS_FLAGS_QUERY);
  pos = PutU16(buf, buf_size, pos, qdcount);
  pos = PutU16(buf, buf_size, pos, 0);  // ANCOUNT
  pos = PutU16(buf, buf_size, pos, 0);  // NSCOUNT

  return PutU16(buf, buf_size, pos, 0);  // ARCOUNT
}

size_t MdnsDnsBuildPtrQuery(uint8_t* buf, size_t buf_size) {
  size_t pos = PutQueryHeader(buf, buf_size, 0, 1);

  pos = Put(buf, buf_size, pos, kShipTcpName, sizeof(kShipTcpName));
  pos = PutU16(buf, buf_size, pos, kMdnsDnsRecordPtr);
  pos = PutU16(buf, buf_size, pos, DNS_CLASS_IN);

  return PacketSize(buf, buf_size, pos);
}

size_t MdnsDnsBuildPtrQueryForService(uint8_t* buf, size_t buf_size, const char* service_name) {
  if (service_name == NULL) {
    return 0;
  }

  size_t pos = PutQueryHeader(buf, buf_size, 0, 1);

  pos = PutName(buf, buf_size, pos, service_name);
  pos = PutU16(buf, buf_size, pos, kMdnsDnsRecordPtr);
  pos = PutU16(buf, buf_size, pos, DNS_CLASS_IN);

  return PacketSize(buf, buf_size, pos);
}

size_t
MdnsDnsBuildResolveQueryForService(uint8_t* buf, size_t buf_size, const char* instance_name, const char* service_name) {
  if ((instance_name == NULL) || (service_name == NULL)) {
    return 0;
  }

  const size_t name_len = strlen(instance_name);
  if (!MdnsDnsIsLabelLength(name_len)) {
    return 0;
  }

  size_t pos = PutQueryHeader(buf, buf_size, 0, 1);

  pos = PutU8(buf, buf_size, pos, (uint8_t)name_len);
  pos = Put(buf, buf_size, pos, instance_name, name_len);
  pos = PutName(buf, buf_size, pos, service_name);
  pos = PutU16(buf, buf_size, pos, DNS_TYPE_ANY);
  pos = PutU16(buf, buf_size, pos, DNS_CLASS_IN);

  return PacketSize(buf, buf_size, pos);
}

size_t MdnsDnsBuildResolveQuery(uint8_t* buf, size_t buf_size, const char* instance_name) {
  if (instance_name == NULL) {
    return 0;
  }

  const size_t name_len = strlen(instance_name);
  if (!MdnsDnsIsLabelLength(name_len)) {
    return 0;
  }

  size_t pos = PutQueryHeader(buf, buf_size, 0, 1);

  pos = PutU8(buf, buf_size, pos, (uint8_t)name_len);
  pos = Put(buf, buf_size, pos, instance_name, name_len);
  pos = Put(buf, buf_size, pos, kShipTcpName, sizeof(kShipTcpName));
  pos = PutU16(buf, buf_size, pos, DNS_TYPE_ANY);
  pos = PutU16(buf, buf_size, pos, DNS_CLASS_IN);

  return PacketSize(buf, buf_size, pos);
}

size_t MdnsDnsBuildHostAddressQuery(uint8_t* buf, size_t buf_size, const char* hostname) {
  if (hostname == NULL) {
    return 0;
  }

  size_t pos = PutQueryHeader(buf, buf_size, 0, 1);

  pos = PutName(buf, buf_size, pos, hostname);
  pos = PutU16(buf, buf_size, pos, kMdnsDnsRecordA);
  pos = PutU16(buf, buf_size, pos, DNS_CLASS_IN);

  return PacketSize(buf, buf_size, pos);
}
