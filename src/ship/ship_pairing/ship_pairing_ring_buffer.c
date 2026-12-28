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
 * @brief Ship Pairing Ring Buffer implementation
 */

#include "src/ship/ship_pairing/ship_pairing_ring_buffer.h"

#include <string.h>

#include "src/common/eebus_arguments.h"

typedef struct {
  ShipPairingRingBufferObject obj;
  ShipPairingRingBuffer buffer;
} ShipPairingRingBufferImpl;

#define SHIP_PAIRING_RING_BUFFER(obj) ((ShipPairingRingBufferImpl*)(obj))
#define SHIP_PAIRING_RING_BUFFER_DATA(obj) (&SHIP_PAIRING_RING_BUFFER(obj)->buffer)

static void Destruct(ShipPairingRingBufferObject* self);
static bool Contains(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry);
static void Add(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry);

static bool HasCurrentEntry(const ShipPairingRingBufferObject* self);
static void CopyTo(const ShipPairingRingBufferObject* self, ShipPairingRingBuffer* destination);
static bool CopyFrom(ShipPairingRingBufferObject* self, const ShipPairingRingBuffer* source);

static const ShipPairingRingBufferInterface ship_pairing_ring_buffer_methods = {
    .destruct          = Destruct,
    .contains          = Contains,
    .add               = Add,
    .has_current_entry = HasCurrentEntry,
    .copy_to           = CopyTo,
    .copy_from         = CopyFrom,
};

static void ShipPairingRingBufferConstruct(ShipPairingRingBufferImpl* self);

/**
 * @brief Index of the entry a new pair is stored at, counting from zero
 *
 * Section 11.2 numbers the entries from one and lets "next" be zero only before
 * anything has ever been stored.
 */
static size_t ShipPairingNextIndex(const ShipPairingRingBuffer* self) {
  return (self->next == 0) ? 0 : (size_t)(self->next - 1);
}

/**
 * @brief Index of the entry of the currently trusted node, section 11.4
 */
static size_t ShipPairingCurrentIndex(const ShipPairingRingBuffer* self) {
  const size_t next = ShipPairingNextIndex(self);
  return (next == 0) ? (SHIP_PAIRING_RING_BUFFER_SIZE - 1) : (next - 1);
}

static void ShipPairingRingBufferCopyTo(char* dst, size_t dst_size, const char* src) {
  const size_t size = (src == NULL) ? 0 : (strlen(src) + 1);

  if ((size == 0) || (size > dst_size)) {
    dst[0] = '\0';
    return;
  }

  memcpy(dst, src, size);
}

void ShipPairingRingBufferConstruct(ShipPairingRingBufferImpl* self) {
  // Override "virtual functions table"
  SHIP_PAIRING_RING_BUFFER_INTERFACE(self) = &ship_pairing_ring_buffer_methods;
  memset(&self->buffer, 0, sizeof(self->buffer));
}

ShipPairingRingBufferObject* ShipPairingRingBufferCreate(void) {
  ShipPairingRingBufferImpl* const self = (ShipPairingRingBufferImpl*)EEBUS_MALLOC(sizeof(ShipPairingRingBufferImpl));
  if (self == NULL) {
    return NULL;
  }

  ShipPairingRingBufferConstruct(self);
  return SHIP_PAIRING_RING_BUFFER_OBJECT(self);
}

void Destruct(ShipPairingRingBufferObject* self) {
  UNUSED(self);
}

bool Contains(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry) {
  const ShipPairingRingBuffer* const ring = SHIP_PAIRING_RING_BUFFER_DATA(self);

  if ((entry == NULL) || (ShipPairingEntryGetAlg(entry) == NULL) || (ShipPairingEntryGetDigest(entry) == NULL)) {
    return false;
  }

  for (size_t i = 0; i < SHIP_PAIRING_RING_BUFFER_SIZE; ++i) {
    const ShipPairingRingEntry* const stored = &ring->entries[i];
    if ((stored->digest[0] != '\0') && (strcmp(stored->alg, ShipPairingEntryGetAlg(entry)) == 0)
        && (strcmp(stored->digest, ShipPairingEntryGetDigest(entry)) == 0)) {
      return true;
    }
  }

  return false;
}

static void ShipPairingRingBufferWriteEntry(ShipPairingRingEntry* stored, const ShipPairingEntry* entry) {
  memset(stored, 0, sizeof(*stored));
  ShipPairingRingBufferCopyTo(stored->alg, sizeof(stored->alg), ShipPairingEntryGetAlg(entry));
  ShipPairingRingBufferCopyTo(stored->digest, sizeof(stored->digest), ShipPairingEntryGetDigest(entry));
}

void Add(ShipPairingRingBufferObject* self, const ShipPairingEntry* entry) {
  ShipPairingRingBuffer* const ring_buffer = SHIP_PAIRING_RING_BUFFER_DATA(self);
  if (entry == NULL) {
    return;
  }

  const size_t index = ShipPairingNextIndex(ring_buffer);

  ShipPairingRingEntry* const stored = &ring_buffer->entries[index];

  ShipPairingRingBufferWriteEntry(stored, entry);

  ring_buffer->next = (uint8_t)((index + 1) % SHIP_PAIRING_RING_BUFFER_SIZE + 1);
}

bool HasCurrentEntry(const ShipPairingRingBufferObject* self) {
  const ShipPairingRingBuffer* const ring = SHIP_PAIRING_RING_BUFFER_DATA(self);
  return (ring->next != 0) && (ring->entries[ShipPairingCurrentIndex(ring)].digest[0] != '\0');
}

void CopyTo(const ShipPairingRingBufferObject* self, ShipPairingRingBuffer* destination) {
  if (destination != NULL) {
    *destination = *SHIP_PAIRING_RING_BUFFER_DATA(self);
  }
}

static bool ShipPairingRingEntryIsValid(const ShipPairingRingEntry* entry) {
  if (entry->digest[0] == '\0') {
    return entry->alg[0] == '\0';
  }

  // The bounded comparison includes the expected algorithm's NUL terminator.
  if (memcmp(entry->alg, SHIP_PAIRING_ALG_HMAC_SHA256, sizeof(SHIP_PAIRING_ALG_HMAC_SHA256)) != 0) {
    return false;
  }

  const size_t digits = SHIP_PAIRING_DIGEST_SIZE * 2;
  if (entry->digest[digits] != '\0') {
    return false;
  }

  for (size_t i = 0; i < digits; ++i) {
    const char c = entry->digest[i];
    if (!(((c >= '0') && (c <= '9')) || ((c >= 'A') && (c <= 'F')))) {
      return false;
    }
  }

  return true;
}

bool CopyFrom(ShipPairingRingBufferObject* self, const ShipPairingRingBuffer* source) {
  if (source == NULL) {
    return false;
  }

  ShipPairingRingBuffer* const ring = SHIP_PAIRING_RING_BUFFER_DATA(self);

  bool valid = source->next <= SHIP_PAIRING_RING_BUFFER_SIZE;
  for (size_t i = 0; valid && (i < SHIP_PAIRING_RING_BUFFER_SIZE); ++i) {
    valid = ShipPairingRingEntryIsValid(&source->entries[i]);
  }

  if (!valid) {
    memset(ring, 0, sizeof(*ring));
    return false;
  }

  *ring = *source;
  return true;
}
