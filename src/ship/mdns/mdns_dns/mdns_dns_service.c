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
 * @brief One service instance of a browse cycle, see mdns_dns_service.h
 */

#include "src/ship/mdns/mdns_dns/mdns_dns_service.h"

#include <string.h>

#include "src/common/eebus_malloc.h"

bool MdnsDnsServiceConstruct(MdnsDnsService* self, MdnsDnsLabel instance_name) {
  memset(self, 0, sizeof(*self));

  if ((instance_name.data == NULL) || (instance_name.len == 0) || (instance_name.len >= MDNS_DNS_INSTANCE_NAME_SIZE)) {
    return false;
  }

  memcpy(self->instance_name, instance_name.data, instance_name.len);

  return true;
}

MdnsDnsService* MdnsDnsServiceCreate(MdnsDnsLabel instance_name) {
  MdnsDnsService* const self = (MdnsDnsService*)EEBUS_MALLOC(sizeof(MdnsDnsService));
  if (self == NULL) {
    return NULL;
  }

  if (!MdnsDnsServiceConstruct(self, instance_name)) {
    MdnsDnsServiceDelete(self);
    return NULL;
  }

  return self;
}

void MdnsDnsServiceDestruct(MdnsDnsService* self) {
  EEBUS_FREE(self->host);
  EEBUS_FREE(self->txt);
}

void MdnsDnsServiceDelete(MdnsDnsService* self) {
  if (self != NULL) {
    MdnsDnsServiceDestruct(self);
    EEBUS_FREE(self);
  }
}

void MdnsDnsServiceSetSrv(MdnsDnsService* self, const MdnsDnsName* host, uint16_t port) {
  // The same SRV again, e.g. in a repeated announcement: nothing changes
  if (self->has_srv && (self->port == port) && MdnsDnsNameEquals(host, self->host)) {
    return;
  }

  // Measure the host first, so it is stored in a string of exactly its size
  size_t host_len = 0;
  if (!MdnsDnsNameToText(host, NULL, 0, &host_len)) {
    return;
  }

  char* const text = (char*)EEBUS_MALLOC(host_len + 1);
  if (text == NULL) {
    return;
  }

  // Cannot fail after the measuring call, but a buffer that was not written must never be stored
  if (!MdnsDnsNameToText(host, text, host_len + 1, NULL)) {
    EEBUS_FREE(text);
    return;
  }

  // The address belongs to the host it was found for: another host needs its own A record
  if (!MdnsDnsServiceHasHost(self, host)) {
    self->has_ip = false;
  }

  EEBUS_FREE(self->host);
  self->host       = text;
  self->port       = port;
  self->has_srv    = true;
  self->is_updated = true;
}

void MdnsDnsServiceSetTxt(MdnsDnsService* self, const uint8_t* txt, size_t txt_len) {
  if ((txt_len == 0) || (txt_len > MDNS_DNS_MAX_TXT_SIZE)) {
    return;
  }

  // The same TXT again, e.g. in a repeated announcement: nothing changes
  if (self->has_txt && (self->txt_len == txt_len) && (memcmp(self->txt, txt, txt_len) == 0)) {
    return;
  }

  uint8_t* const data = (uint8_t*)EEBUS_MALLOC(txt_len);
  if (data == NULL) {
    return;
  }

  memcpy(data, txt, txt_len);

  EEBUS_FREE(self->txt);
  self->txt        = data;
  self->txt_len    = (uint16_t)txt_len;
  self->has_txt    = true;
  self->is_updated = true;
}

void MdnsDnsServiceSetAddress(MdnsDnsService* self, const uint8_t ip[4]) {
  if (self->has_ip && (memcmp(self->ip, ip, sizeof(self->ip)) == 0)) {
    return;
  }

  memcpy(self->ip, ip, sizeof(self->ip));
  self->has_ip     = true;
  self->is_updated = true;
}

bool MdnsDnsServiceTakeUpdate(MdnsDnsService* self) {
  if (!self->is_updated || !self->has_srv || !self->has_txt) {
    return false;
  }

  self->is_updated = false;
  return true;
}

bool MdnsDnsServiceHasHost(const MdnsDnsService* self, const MdnsDnsName* name) {
  return self->has_srv && MdnsDnsNameEquals(name, self->host);
}

bool MdnsDnsServiceIsComplete(const MdnsDnsService* self) {
  return self->has_srv && self->has_txt && self->has_ip;
}
