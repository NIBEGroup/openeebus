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
#ifndef TESTS_SRC_SHIP_MDNS_MDNS_DNS_MDNS_DNS_PACKET_H_
#define TESTS_SRC_SHIP_MDNS_MDNS_DNS_MDNS_DNS_PACKET_H_

// Builds DNS response packets for the tests of the mDNS modules

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"

namespace mdns_dns_test {

using Bytes = std::vector<uint8_t>;

inline void PutU16(Bytes& b, uint16_t v) {
  b.push_back(static_cast<uint8_t>(v >> 8));
  b.push_back(static_cast<uint8_t>(v & 0xFF));
}

// "a.b.c" -> length-prefixed labels and the terminating zero
inline void PutName(Bytes& b, const std::string& name) {
  size_t start = 0;
  while (start < name.size()) {
    size_t dot = name.find('.', start);
    if (dot == std::string::npos) {
      dot = name.size();
    }

    b.push_back(static_cast<uint8_t>(dot - start));
    b.insert(b.end(), name.begin() + start, name.begin() + dot);
    start = dot + 1;
  }

  b.push_back(0);
}

// One label as it is, dots included
inline void PutLabel(Bytes& b, const std::string& label) {
  b.push_back(static_cast<uint8_t>(label.size()));
  b.insert(b.end(), label.begin(), label.end());
}

// A compression pointer to the name at the given offset of the packet
inline void PutPointer(Bytes& b, uint16_t offset) {
  PutU16(b, 0xC000 | offset);
}

inline void PutRecord(Bytes& b, const std::string& name, uint16_t type, const Bytes& rdata) {
  PutName(b, name);
  PutU16(b, type);
  PutU16(b, 0x8001);                      // cache flush + IN
  b.insert(b.end(), {0, 0, 0x11, 0x94});  // TTL
  PutU16(b, static_cast<uint16_t>(rdata.size()));
  b.insert(b.end(), rdata.begin(), rdata.end());
}

inline Bytes PtrRdata(const std::string& instance) {
  Bytes r;
  PutName(r, instance + "._ship._tcp.local");
  return r;
}

inline Bytes SrvRdata(uint16_t port, const std::string& host) {
  Bytes r;
  PutU16(r, 0);
  PutU16(r, 0);
  PutU16(r, port);
  PutName(r, host);
  return r;
}

inline Bytes TxtRdata(const std::string& txt) {
  Bytes r;
  r.push_back(static_cast<uint8_t>(txt.size()));
  r.insert(r.end(), txt.begin(), txt.end());
  return r;
}

// A response with the given records, an = number of answers, the rest are additional records
inline Bytes Response(uint16_t answers, uint16_t additionals, const Bytes& records, uint16_t flags = 0x8400) {
  Bytes b;
  PutU16(b, 0);
  PutU16(b, flags);
  PutU16(b, 0);
  PutU16(b, answers);
  PutU16(b, 0);
  PutU16(b, additionals);
  b.insert(b.end(), records.begin(), records.end());
  return b;
}

// The name at the given offset of a packet
inline MdnsDnsName NameAt(const Bytes& msg, size_t offset = 0) {
  return MdnsDnsName{msg.data(), msg.size(), offset};
}

// The bytes of a string
inline const uint8_t* Raw(const std::string& s) {
  return reinterpret_cast<const uint8_t*>(s.data());
}

}  // namespace mdns_dns_test

#endif  // TESTS_SRC_SHIP_MDNS_MDNS_DNS_MDNS_DNS_PACKET_H_
