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
 * @brief A name inside a DNS message, see mdns_dns_name.h
 */

#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"

#include <string.h>

#include "src/common/string_util.h"

// Every label of a name in the packet starts with a head byte (RFC 1035, 4.1.4). Its top two bits tell the type:
//   00  A text label: the head byte is the length of the label (0..63) and that many text bytes follow. The length 0 is
//       the root label, which ends the name.
//   11  A compression pointer: the low 6 bits of the head byte and the next byte are the offset of the rest of the name
//   01, 10  Reserved, not in use. A name with such a label is malformed.
#define DNS_LABEL_PTR 0xC0u
#define DNS_MAX_NAME 256u
#define DNS_MAX_JUMPS 10u

static bool IsPointer(uint8_t label_head) {
  return (label_head & DNS_LABEL_PTR) == DNS_LABEL_PTR;
}

// The label at pos is of a type in use and lies within the packet. The root, a label of the length 0, is valid: callers
// that care about it check it first.
static bool IsValidLabel(const MdnsDnsName* name, size_t pos) {
  const uint8_t label_head = name->msg[pos];
  // The head byte and the text that it counts
  const size_t label_end = pos + 1u + label_head;
  return ((label_head & DNS_LABEL_PTR) == 0) && (label_end <= name->msg_len);
}

size_t MdnsDnsNameGetWireSize(const MdnsDnsName* name) {
  size_t pos   = name->offset;
  size_t loops = 0;

  while (pos < name->msg_len) {
    const uint8_t label_head = name->msg[pos];
    if (label_head == 0) {
      return (pos + 1) - name->offset;
    }

    if (IsPointer(label_head)) {
      return (pos + 1 < name->msg_len) ? (pos + 2) - name->offset : 0;
    }

    // Reserved label types and labels that run past the end of the packet are malformed
    if (!IsValidLabel(name, pos) || (++loops > 128u)) {
      return 0;
    }

    pos += 1u + label_head;
  }

  return 0;
}

// Moves pos to the target of the compression pointer there. Fails if the pointer is cut off, or after more than
// DNS_MAX_JUMPS pointers of one name, which would be a loop.
static bool FollowPointer(const MdnsDnsName* name, size_t* pos, size_t* jumps) {
  if ((*pos + 1 >= name->msg_len) || (++*jumps > DNS_MAX_JUMPS)) {
    return false;
  }

  *pos = ((size_t)(name->msg[*pos] & ~DNS_LABEL_PTR) << 8) | name->msg[*pos + 1];
  return true;
}

// Writes the text and the terminator after it at buf[pos]. With buf == NULL it only measures: nothing is written and
// everything fits. Returns false if the text and the terminator do not fit into buf_size.
static bool WriteText(char* buf, size_t buf_size, size_t pos, const uint8_t* text, size_t text_len, char terminator) {
  if (buf == NULL) {
    return true;
  }

  if (pos + text_len + 1 > buf_size) {
    return false;
  }

  if (text_len > 0) {
    memcpy(buf + pos, text, text_len);
  }

  buf[pos + text_len] = terminator;
  return true;
}

bool MdnsDnsNameToText(const MdnsDnsName* name, char* buf, size_t buf_size, size_t* text_len) {
  size_t pos     = name->offset;
  size_t out_pos = 0;
  size_t jumps   = 0;

  while (pos < name->msg_len) {
    const uint8_t label_head = name->msg[pos];

    if (label_head == 0) {
      // Every label added a dot, drop the last one
      if (out_pos > 0) {
        out_pos--;
      }

      if (!WriteText(buf, buf_size, out_pos, NULL, 0, '\0')) {
        return false;
      }

      if (text_len != NULL) {
        *text_len = out_pos;
      }

      return true;
    } else if (IsPointer(label_head)) {
      if (!FollowPointer(name, &pos, &jumps)) {
        return false;
      }
    } else {
      if (!IsValidLabel(name, pos)) {
        return false;
      }

      if (out_pos + label_head + 1 >= DNS_MAX_NAME) {
        return false;
      }

      if (!WriteText(buf, buf_size, out_pos, name->msg + pos + 1, label_head, '.')) {
        return false;
      }

      out_pos += label_head + 1u;
      pos += 1u + label_head;
    }
  }

  return false;
}

static const MdnsDnsLabel kMdnsDnsLabelNull = {NULL, 0};

MdnsDnsLabel MdnsDnsNameFirstLabel(const MdnsDnsName* name) {
  size_t pos   = name->offset;
  size_t jumps = 0;

  while (pos < name->msg_len) {
    const uint8_t label_head = name->msg[pos];

    if (IsPointer(label_head)) {
      if (!FollowPointer(name, &pos, &jumps)) {
        return kMdnsDnsLabelNull;
      }

      continue;
    }

    // The root has no label
    if ((label_head == 0) || !IsValidLabel(name, pos)) {
      return kMdnsDnsLabelNull;
    }

    return (MdnsDnsLabel){.data = name->msg + pos + 1, .len = label_head};
  }

  return kMdnsDnsLabelNull;
}

bool MdnsDnsNameIsInstanceOf(const MdnsDnsName* name, const char* service_name) {
  size_t pos   = name->offset;
  size_t jumps = 0;

  while (pos < name->msg_len) {
    const uint8_t label_head = name->msg[pos];

    if (IsPointer(label_head)) {
      if (!FollowPointer(name, &pos, &jumps)) {
        return false;
      }

      continue;
    }

    // The root is no instance label
    if ((label_head == 0) || !IsValidLabel(name, pos)) {
      return false;
    }

    // What follows the instance label has to be the service name, which can be reached by a pointer
    const MdnsDnsName service = {.msg = name->msg, .msg_len = name->msg_len, .offset = pos + 1u + label_head};
    return MdnsDnsNameEquals(&service, service_name);
  }

  return false;
}

bool MdnsDnsNameEquals(const MdnsDnsName* name, const char* text) {
  const size_t text_len = strlen(text);

  size_t pos          = name->offset;
  size_t text_pos     = 0;
  size_t jumps        = 0;
  bool is_first_label = true;

  while (pos < name->msg_len) {
    const uint8_t label_head = name->msg[pos];

    if (label_head == 0) {
      return text_pos == text_len;
    }

    if (IsPointer(label_head)) {
      if (!FollowPointer(name, &pos, &jumps)) {
        return false;
      }

      continue;
    }

    if (!IsValidLabel(name, pos)) {
      return false;
    }

    if (!is_first_label) {
      if ((text_pos >= text_len) || (text[text_pos] != '.')) {
        return false;
      }

      text_pos++;
    }

    const char* const label = (const char*)(name->msg + pos + 1);
    if ((text_pos + label_head > text_len) || !StringNEqualsIgnoreCase(text + text_pos, label, label_head)) {
      return false;
    }

    text_pos += label_head;
    is_first_label = false;
    pos += 1u + label_head;
  }

  return false;
}
