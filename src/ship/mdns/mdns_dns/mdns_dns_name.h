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
 * @brief A DNS name in a received message
 */

#ifndef SRC_SHIP_MDNS_MDNS_DNS_NAME_H_
#define SRC_SHIP_MDNS_MDNS_DNS_NAME_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/** The longest label of a name (RFC 1035 section 2.3.4) */
#define MDNS_DNS_MAX_LABEL_LEN 63u

/** Whether @p len is a valid length of a label: it is not empty and not longer than MDNS_DNS_MAX_LABEL_LEN */
static inline bool MdnsDnsIsLabelLength(size_t len) {
  return (len > 0) && (len <= MDNS_DNS_MAX_LABEL_LEN);
}

/**
 * A name inside a response packet. Its labels may end with a compression pointer to an earlier part of the packet, so
 * it only means something together with the packet: it is valid as long as @p msg is.
 */
typedef struct MdnsDnsName {
  const uint8_t* msg;
  size_t msg_len;
  size_t offset;
} MdnsDnsName;

/** A label of a name. It is not NUL terminated and points into the packet, so it is valid as long as the packet is. */
typedef struct MdnsDnsLabel {
  const uint8_t* data;
  size_t len;
} MdnsDnsLabel;

/**
 * @brief Gets the first label of a name. For the name of a service instance this is the instance name, even if it
 *        contains dots.
 * @param name Name
 * @return The label, or one with NULL data if the name is malformed or has no label
 */
MdnsDnsLabel MdnsDnsNameFirstLabel(const MdnsDnsName* name);

/**
 * @brief Checks that a name is of a service instance: one instance label followed by the service name
 * @param name Name, e.g. "Demo._ship._tcp.local"
 * @param service_name Service name as dotted text, e.g. "_ship._tcp.local", without a trailing dot
 * @return true if the name is well formed, its first label is not the root and the rest of it is equal to
 *         @p service_name, ignoring the case of ASCII letters
 */
bool MdnsDnsNameIsInstanceOf(const MdnsDnsName* name, const char* service_name);

/**
 * @brief Writes the name as dotted text without the trailing dot
 * @param name Name
 * @param[out] buf Receives the text with its NUL. NULL only measures, so a call with NULL tells how large buf has to
 *        be (text_len + 1).
 * @param buf_size Size of buf
 * @param[out] text_len Receives the length of the text without the NUL, can be NULL
 * @return false if the name is malformed, longer than 255 bytes or does not fit into @p buf_size
 */
bool MdnsDnsNameToText(const MdnsDnsName* name, char* buf, size_t buf_size, size_t* text_len);

/**
 * @brief Compares a name with dotted text without building the decompressed name
 * @param name Name
 * @param text Text such as "myhost.local", without a trailing dot
 * @return true if the name is well formed and equal to the text, ignoring the case of ASCII letters (see
 *         StringNEqualsIgnoreCase())
 */
bool MdnsDnsNameEquals(const MdnsDnsName* name, const char* text);

/**
 * @brief Gets the number of bytes the name takes in the packet at its offset: its labels and the terminating zero or
 *        the compression pointer that ends it
 * @param name Name
 * @return The size, or 0 if the name is malformed: it runs past the end of the packet, has a reserved label type
 *         (0x40..0xBF as the first byte of a label) or has too many labels
 */
size_t MdnsDnsNameGetWireSize(const MdnsDnsName* name);

#ifdef __cplusplus
}

#endif  // __cplusplus

#endif  // SRC_SHIP_MDNS_MDNS_DNS_NAME_H_
