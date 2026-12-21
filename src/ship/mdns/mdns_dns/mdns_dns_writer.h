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
 * @brief Helpers to write a DNS packet and to read a 16-bit field, shared by the files of the mDNS DNS layer
 *
 * Every writer takes the buffer, its size and the current position and returns the position after what it wrote,
 * whether it fitted or not. With buf == NULL they only measure. A packet is therefore built once to measure it and
 * once more to fill the buffer.
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_WRITER_H_
#define SRC_SHIP_MDNS_MDNS_DNS_WRITER_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"

// The position that marks a packet that cannot be built, e.g. a name with a label that is too long
#define WRITE_FAILED SIZE_MAX

// Writes len bytes at buf[pos] if they fit and returns the position after them, whether they fit or not. With
// buf == NULL it only measures. A failed position stays failed.
size_t Put(uint8_t* buf, size_t buf_size, size_t pos, const void* data, size_t len);

static inline size_t PutU8(uint8_t* buf, size_t buf_size, size_t pos, uint8_t value) {
  return Put(buf, buf_size, pos, &value, sizeof(value));
}

size_t PutU16(uint8_t* buf, size_t buf_size, size_t pos, uint16_t value);

static inline size_t PutU32(uint8_t* buf, size_t buf_size, size_t pos, uint32_t value) {
  const uint8_t bytes[4] = {(uint8_t)(value >> 24), (uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value};
  return Put(buf, buf_size, pos, bytes, sizeof(bytes));
}

// Writes the dotted name as labels, followed by the root label. An empty name, an empty label ("a..b", ".a") and a
// label longer than MDNS_DNS_MAX_LABEL_LEN fail. One trailing dot is allowed.
size_t PutName(uint8_t* buf, size_t buf_size, size_t pos, const char* name);

// Reads a big-endian 16-bit value from p, the counterpart of PutU16. The caller makes sure that two bytes are there.
static inline uint16_t GetU16(const uint8_t* p) {
  return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

// The length of the packet that was written up to pos, or 0 if it does not fit into the buffer or could not be built.
// With buf == NULL it is the length the packet would have.
static inline size_t PacketSize(const uint8_t* buf, size_t buf_size, size_t pos) {
  if ((pos == WRITE_FAILED) || ((buf != NULL) && (pos > buf_size))) {
    return 0;
  }

  return pos;
}

#endif  // SRC_SHIP_MDNS_MDNS_DNS_WRITER_H_
