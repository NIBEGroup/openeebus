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
 * @brief The records of a DNS-SD response packet, see mdns_dns_record_iterator.h
 */

#include "src/ship/mdns/mdns_dns/mdns_dns_record_iterator.h"

#include <string.h>

#include "src/ship/mdns/mdns_dns/mdns_dns_wire.h"

// The name is read in place from the whole packet, so a name that is not terminated within the data of its record
// would go on into the next record. The name has to end within the @p data_len bytes it may take (the terminating zero
// or the compression pointer included). A compression pointer can point anywhere into the packet.
static bool IsTargetWithinData(const MdnsDnsName* target, size_t data_len) {
  const size_t wire_size = MdnsDnsNameGetWireSize(target);

  return (wire_size != 0) && (wire_size <= data_len);
}

static bool FillPtr(MdnsDnsRecordIterator* it, size_t data_pos, uint16_t data_len) {
  const MdnsDnsName target = {.msg = it->msg, .msg_len = it->msg_len, .offset = data_pos};
  if (!IsTargetWithinData(&target, data_len)) {
    return false;
  }

  it->record.type   = kMdnsDnsRecordPtr;
  it->record.target = target;

  return true;
}

static bool FillSrv(MdnsDnsRecordIterator* it, size_t data_pos, uint16_t data_len) {
  if (data_len <= DNS_SRV_TARGET_OFFSET) {
    return false;
  }

  const MdnsDnsName target = {.msg = it->msg, .msg_len = it->msg_len, .offset = data_pos + DNS_SRV_TARGET_OFFSET};
  if (!IsTargetWithinData(&target, data_len - DNS_SRV_TARGET_OFFSET)) {
    return false;
  }

  const uint8_t* const port_data = &it->msg[data_pos + DNS_SRV_PORT_OFFSET];

  it->record.type   = kMdnsDnsRecordSrv;
  it->record.target = target;
  it->record.port   = (uint16_t)((port_data[0] << 8) | port_data[1]);

  return true;
}

static bool FillTxt(MdnsDnsRecordIterator* it, size_t data_pos, uint16_t data_len) {
  it->record.type     = kMdnsDnsRecordTxt;
  it->record.data     = it->msg + data_pos;
  it->record.data_len = data_len;

  return true;
}

static bool FillA(MdnsDnsRecordIterator* it, size_t data_pos, uint16_t data_len) {
  if (data_len != 4u) {
    return false;
  }

  it->record.type     = kMdnsDnsRecordA;
  it->record.data     = it->msg + data_pos;
  it->record.data_len = data_len;

  return true;
}

// Sets it->record from the data of a record whose header was read, or returns false if its type is not of interest or
// its data is too short for the type, or the target name of a PTR or SRV does not end within the data
static bool
FillRecord(MdnsDnsRecordIterator* it, size_t name_pos, uint16_t dns_type, size_t data_pos, uint16_t data_len) {
  memset(&it->record, 0, sizeof(it->record));
  it->record.owner = (MdnsDnsName){.msg = it->msg, .msg_len = it->msg_len, .offset = name_pos};

  switch (dns_type) {
    case kMdnsDnsRecordPtr: return FillPtr(it, data_pos, data_len);
    case kMdnsDnsRecordSrv: return FillSrv(it, data_pos, data_len);
    case kMdnsDnsRecordTxt: return FillTxt(it, data_pos, data_len);
    case kMdnsDnsRecordA: return FillA(it, data_pos, data_len);
    default: return false;
  }
}

// Moves to the next record of a supported type. Returns false if there is none.
static bool NextSupportedRecord(MdnsDnsRecordIterator* it) {
  while ((it->remaining > 0) && (it->pos < it->msg_len)) {
    it->remaining--;

    // The name of the record is not decoded: the caller compares what it needs in place
    const size_t name_pos   = it->pos;
    const MdnsDnsName name  = {.msg = it->msg, .msg_len = it->msg_len, .offset = name_pos};
    const size_t name_bytes = MdnsDnsNameGetWireSize(&name);
    size_t pos              = name_pos + name_bytes;
    if ((name_bytes == 0) || (pos + DNS_RR_FIXED_SIZE > it->msg_len)) {
      it->remaining = 0;
      return false;
    }

    const uint8_t* const header = it->msg + pos;
    // The TTL is ignored
    const uint16_t dns_type  = (uint16_t)((header[0] << 8) | header[1]);
    const uint16_t dns_class = (uint16_t)(((header[2] << 8) | header[3]) & ~DNS_CLASS_FLUSH);
    const uint16_t data_len  = (uint16_t)((header[8] << 8) | header[9]);
    pos += DNS_RR_FIXED_SIZE;

    if (pos + data_len > it->msg_len) {
      it->remaining = 0;
      return false;
    }

    it->pos = pos + data_len;
    if ((dns_class == DNS_CLASS_IN) && FillRecord(it, name_pos, dns_type, pos, data_len)) {
      return true;
    }
  }

  return false;
}

void MdnsDnsRecordIteratorConstruct(MdnsDnsRecordIterator* it, const uint8_t* msg, size_t msg_len) {
  memset(it, 0, sizeof(*it));
  it->msg     = msg;
  it->msg_len = msg_len;
  it->pos     = DNS_HDR_SIZE;
  it->is_done = true;

  // Only a response has records
  if ((msg == NULL) || (msg_len < DNS_HDR_SIZE) || !(msg[2] & DNS_FLAGS_QR_RESPONSE)) {
    return;
  }

  const uint16_t qd = (uint16_t)((msg[4] << 8) | msg[5]);
  const uint16_t an = (uint16_t)((msg[6] << 8) | msg[7]);
  const uint16_t ar = (uint16_t)((msg[10] << 8) | msg[11]);

  // Skip question section
  size_t pos = DNS_HDR_SIZE;
  for (uint16_t q = 0; q < qd && pos < msg_len; q++) {
    const MdnsDnsName question = {.msg = msg, .msg_len = msg_len, .offset = pos};

    const size_t skip = MdnsDnsNameGetWireSize(&question);
    if (!skip) {
      return;
    }

    pos += skip + DNS_QUESTION_FIXED_SIZE;
  }

  it->pos       = pos;
  it->remaining = (size_t)an + ar;
  it->is_done   = !NextSupportedRecord(it);
}

void MdnsDnsRecordIteratorNext(MdnsDnsRecordIterator* it) {
  if (!it->is_done) {
    it->is_done = !NextSupportedRecord(it);
  }
}

const MdnsDnsRecord* MdnsDnsRecordIteratorGet(const MdnsDnsRecordIterator* it) {
  return it->is_done ? NULL : &it->record;
}

bool MdnsDnsRecordIteratorIsDone(const MdnsDnsRecordIterator* it) {
  return it->is_done;
}
