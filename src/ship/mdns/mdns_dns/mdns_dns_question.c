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
 * @brief The questions of an mDNS query packet, see mdns_dns_question.h
 */

#include "src/ship/mdns/mdns_dns/mdns_dns_question.h"

#include <string.h>

#include "src/common/string_util.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_record_iterator.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_wire.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_writer.h"

#define DNS_TYPE_ANY 255u
#define DNS_CLASS_MASK 0x7FFFu     // Without the unicast-response bit that a question has in place of the flush bit
#define DNS_FLAGS_QR_OPCODE 0xF8u  // QR and the opcode, in the first byte of the flags: both have to be zero
#define DNS_QDCOUNT_OFFSET 4u
#define DNS_FLAGS_OFFSET 2u

static bool IsInClass(uint16_t qclass) {
  const uint16_t cls = qclass & DNS_CLASS_MASK;
  return (cls == DNS_CLASS_IN) || (cls == DNS_TYPE_ANY);
}

static bool AsksForType(uint16_t qtype, MdnsDnsRecordType type) {
  return (qtype == (uint16_t)type) || (qtype == DNS_TYPE_ANY);
}

static bool IsInstance(const MdnsDnsName* name, const char* service_name, const char* instance_name) {
  if (!MdnsDnsNameIsInstanceOf(name, service_name)) {
    return false;
  }

  const MdnsDnsLabel label = MdnsDnsNameFirstLabel(name);

  // Compare the whole instance name: the comparison below only looks at label.len characters,
  // so without this a label that is a prefix of the instance name would match
  if (label.len != strlen(instance_name)) {
    return false;
  }

  return StringNEqualsIgnoreCase((const char*)label.data, instance_name, label.len);
}

bool MdnsDnsQueryAsksForService(
    const uint8_t* msg,
    size_t msg_len,
    const char* service_name,
    const char* instance_name
) {
  if ((msg == NULL) || (service_name == NULL) || (instance_name == NULL)) {
    return false;
  }

  // Too short to hold the header, so the flags below cannot be read
  if (msg_len < DNS_HDR_SIZE) {
    return false;
  }

  // Only standard queries: a response, or a query with an opcode other than 0, is not asked of us
  if ((msg[DNS_FLAGS_OFFSET] & DNS_FLAGS_QR_OPCODE) != 0) {
    return false;
  }

  size_t pos = DNS_HDR_SIZE;

  const uint16_t question_cnt = GetU16(&msg[DNS_QDCOUNT_OFFSET]);

  for (uint16_t i = 0; i < question_cnt; i++) {
    const MdnsDnsName name = {.msg = msg, .msg_len = msg_len, .offset = pos};
    const size_t name_size = MdnsDnsNameGetWireSize(&name);
    if ((name_size == 0) || (pos + name_size + DNS_QUESTION_FIXED_SIZE > msg_len)) {
      return false;
    }

    const uint16_t qtype  = GetU16(&msg[pos + name_size]);
    const uint16_t qclass = GetU16(&msg[pos + name_size + 2u]);
    pos += name_size + DNS_QUESTION_FIXED_SIZE;

    if (!IsInClass(qclass)) {
      continue;
    }

    if (AsksForType(qtype, kMdnsDnsRecordPtr) && MdnsDnsNameEquals(&name, service_name)) {
      return true;
    }

    if ((AsksForType(qtype, kMdnsDnsRecordSrv) || AsksForType(qtype, kMdnsDnsRecordTxt))
        && IsInstance(&name, service_name, instance_name)) {
      return true;
    }
  }

  return false;
}
