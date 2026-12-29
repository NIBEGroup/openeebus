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
 * @brief The response packet of an mDNS responder that announces a service, see mdns_dns_response.h
 */

#include "src/ship/mdns/mdns_dns/mdns_dns_response.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_record_iterator.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_wire.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_writer.h"

#define DNS_FLAGS_RESPONSE_AUTHORITATIVE 0x8400u  // QR and AA (RFC 6762 section 18.4)
#define DNS_RESPONSE_ID 0x0000u                   // Multicast responses use ID 0 (RFC 6762 section 18.1)

#define IPV4_SIZE 4u
#define SRV_FIXED_RDATA_SIZE 6u  // Priority, weight and port, in front of the target

// Encoded "local"; the terminating NUL of the literal is the root label
static const char kLocalName[] = "\x05local";

static bool IsLabel(const char* label) {
  return (label != NULL) && MdnsDnsIsLabelLength(strlen(label));
}

// Writes a label: its length byte, then its characters
static size_t PutLabel(uint8_t* buf, size_t buf_size, size_t pos, const char* label) {
  const size_t len = strlen(label);

  pos = PutU8(buf, buf_size, pos, (uint8_t)len);

  return Put(buf, buf_size, pos, label, len);
}

// Writes label.rest, where rest is a dotted name
static size_t PutLabelAndName(uint8_t* buf, size_t buf_size, size_t pos, const char* label, const char* rest) {
  pos = PutLabel(buf, buf_size, pos, label);

  return PutName(buf, buf_size, pos, rest);
}

// Writes the host name: label.local
static size_t PutHostName(uint8_t* buf, size_t buf_size, size_t pos, const char* host_label) {
  pos = PutLabel(buf, buf_size, pos, host_label);

  return Put(buf, buf_size, pos, kLocalName, sizeof(kLocalName));
}

// Writes what follows the owner name of a record: type, class, TTL and the length of the data
static size_t
PutRecordFixed(uint8_t* buf, size_t buf_size, size_t pos, uint16_t type, uint16_t cls, uint32_t ttl, size_t rd_len) {
  if (rd_len > UINT16_MAX) {
    return WRITE_FAILED;
  }

  pos = PutU16(buf, buf_size, pos, type);
  pos = PutU16(buf, buf_size, pos, cls);
  pos = PutU32(buf, buf_size, pos, ttl);

  return PutU16(buf, buf_size, pos, (uint16_t)rd_len);
}

// Length of a dotted name on the wire, or SIZE_MAX if it is not valid
static size_t NameWireSize(const char* name) {
  return PutName(NULL, 0, 0, name);
}

// The PTR record: the service type points at the instance. It is shared, so the cache-flush bit stays clear
static size_t
PutPtr(const MdnsDnsServiceResponse* response, uint8_t* buf, size_t buf_size, size_t pos, size_t service_wire_size) {
  const size_t data_len = 1u + strlen(response->instance_name) + service_wire_size;

  pos = PutName(buf, buf_size, pos, response->service_name);
  pos = PutRecordFixed(buf, buf_size, pos, kMdnsDnsRecordPtr, DNS_CLASS_IN, response->ttl_seconds, data_len);

  return PutLabelAndName(buf, buf_size, pos, response->instance_name, response->service_name);
}

static size_t PutSrv(const MdnsDnsServiceResponse* response, uint8_t* buf, size_t buf_size, size_t pos) {
  const size_t target_size = 1u + strlen(response->host_name) + sizeof(kLocalName);
  const size_t data_len    = SRV_FIXED_RDATA_SIZE + target_size;

  pos = PutLabelAndName(buf, buf_size, pos, response->instance_name, response->service_name);
  pos = PutRecordFixed(buf, buf_size, pos, kMdnsDnsRecordSrv, DNS_CLASS_IN_FLUSH, response->ttl_seconds, data_len);
  pos = PutU16(buf, buf_size, pos, 0);  // Priority
  pos = PutU16(buf, buf_size, pos, 0);  // Weight
  pos = PutU16(buf, buf_size, pos, response->port);

  return PutHostName(buf, buf_size, pos, response->host_name);
}

static size_t PutTxt(const MdnsDnsServiceResponse* response, uint8_t* buf, size_t buf_size, size_t pos) {
  const uint8_t empty_txt = 0;  // A TXT record without strings still holds one empty string (RFC 6763 section 6.1)
  const bool has_txt      = (response->txt != NULL) && (response->txt_len > 0);
  const uint8_t* data     = has_txt ? response->txt : &empty_txt;
  const size_t data_len   = has_txt ? response->txt_len : 1u;

  pos = PutLabelAndName(buf, buf_size, pos, response->instance_name, response->service_name);
  pos = PutRecordFixed(buf, buf_size, pos, kMdnsDnsRecordTxt, DNS_CLASS_IN_FLUSH, response->ttl_seconds, data_len);

  return Put(buf, buf_size, pos, data, data_len);
}

static size_t PutAddress(const MdnsDnsServiceResponse* response, uint8_t* buf, size_t buf_size, size_t pos) {
  pos = PutHostName(buf, buf_size, pos, response->host_name);
  pos = PutRecordFixed(buf, buf_size, pos, kMdnsDnsRecordA, DNS_CLASS_IN_FLUSH, response->host_ttl_seconds, IPV4_SIZE);

  return Put(buf, buf_size, pos, response->ip, IPV4_SIZE);
}

size_t MdnsDnsBuildServiceResponse(uint8_t* buf, size_t buf_size, const MdnsDnsServiceResponse* response) {
  if (response == NULL) {
    return 0;
  }

  // The instance and host names are single labels. The labels of the service name are checked by NameWireSize() below
  if (!IsLabel(response->instance_name) || !IsLabel(response->host_name) || (response->service_name == NULL)) {
    return 0;
  }

  const size_t service_wire_size = NameWireSize(response->service_name);
  if (service_wire_size == WRITE_FAILED) {
    return 0;
  }

  const uint16_t answer_count = (response->ip != NULL) ? 4u : 3u;

  size_t pos = PutU16(buf, buf_size, 0, DNS_RESPONSE_ID);

  pos = PutU16(buf, buf_size, pos, DNS_FLAGS_RESPONSE_AUTHORITATIVE);
  pos = PutU16(buf, buf_size, pos, 0);  // QDCOUNT
  pos = PutU16(buf, buf_size, pos, answer_count);
  pos = PutU16(buf, buf_size, pos, 0);  // NSCOUNT
  pos = PutU16(buf, buf_size, pos, 0);  // ARCOUNT

  pos = PutPtr(response, buf, buf_size, pos, service_wire_size);
  pos = PutSrv(response, buf, buf_size, pos);
  pos = PutTxt(response, buf, buf_size, pos);
  if (response->ip != NULL) {
    pos = PutAddress(response, buf, buf_size, pos);
  }

  return PacketSize(buf, buf_size, pos);
}
