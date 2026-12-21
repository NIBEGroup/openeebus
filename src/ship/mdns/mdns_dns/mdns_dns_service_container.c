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
 * @brief The services of one browse cycle, see mdns_dns_service_container.h
 */

#include "src/ship/mdns/mdns_dns/mdns_dns_service_container.h"

#include <string.h>

#include "src/common/string_util.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"
#include "src/ship/mdns/mdns_dns/mdns_dns_record_iterator.h"

// The socket of a browse cycle sees all mDNS traffic, so a record is used only if it is of the service of the container
// (this one unless the container was constructed for another)
static const char kShipServiceName[] = "_ship._tcp.local";

static void DeleteService(void* service) {
  MdnsDnsServiceDelete((MdnsDnsService*)service);
}

void MdnsDnsServiceContainerConstructForService(
    MdnsDnsServiceContainer* self,
    size_t max_services,
    const char* service_name,
    bool is_txt_only
) {
  VectorConstructWithDeallocator(&self->items, DeleteService);
  self->max_services = max_services;
  self->service_name = service_name;
  self->is_txt_only  = is_txt_only;
}

void MdnsDnsServiceContainerConstruct(MdnsDnsServiceContainer* self, size_t max_services) {
  MdnsDnsServiceContainerConstructForService(self, max_services, kShipServiceName, false);
}

void MdnsDnsServiceContainerDestruct(MdnsDnsServiceContainer* self) {
  MdnsDnsServiceContainerClear(self);
  VectorDestruct(&self->items);
}

void MdnsDnsServiceContainerClear(MdnsDnsServiceContainer* self) {
  // VectorFreeElements() leaves the emptied slots counted: without VectorClear() the vector would grow with every cycle
  VectorFreeElements(&self->items);
  VectorClear(&self->items);
}

EebusError MdnsDnsServiceContainerAdd(MdnsDnsServiceContainer* self, MdnsDnsLabel instance_name) {
  if ((instance_name.data == NULL) || (instance_name.len == 0) || (instance_name.len >= MDNS_DNS_INSTANCE_NAME_SIZE)) {
    return kEebusErrorInputArgument;
  }

  if (VectorGetSize(&self->items) >= self->max_services) {
    return kEebusErrorMemory;
  }

  MdnsDnsService* const service = MdnsDnsServiceCreate(instance_name);
  if (service == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  VectorPushBack(&self->items, service);

  return kEebusErrorOk;
}

MdnsDnsService* MdnsDnsServiceContainerFind(const MdnsDnsServiceContainer* self, MdnsDnsLabel instance_name) {
  for (size_t i = 0; i < VectorGetSize(&self->items); i++) {
    MdnsDnsService* const service = (MdnsDnsService*)VectorGetElement(&self->items, i);
    // The same name in another case is the same instance
    if ((strlen(service->instance_name) == instance_name.len)
        && StringNEqualsIgnoreCase(service->instance_name, (const char*)instance_name.data, instance_name.len)) {
      return service;
    }
  }

  return NULL;
}

size_t MdnsDnsServiceContainerGetSize(const MdnsDnsServiceContainer* self) {
  return VectorGetSize(&self->items);
}

MdnsDnsService* MdnsDnsServiceContainerGet(const MdnsDnsServiceContainer* self, size_t index) {
  return (MdnsDnsService*)VectorGetElement(&self->items, index);
}

// The service that a SRV or TXT record belongs to: the first label of its name is the instance name. A record of
// another service type, e.g. "Demo._printer._tcp.local", belongs to none, even if an instance has the same name.
static MdnsDnsService* FindOwner(const MdnsDnsServiceContainer* self, const MdnsDnsName* owner) {
  if (!MdnsDnsNameIsInstanceOf(owner, self->service_name)) {
    return NULL;
  }

  const MdnsDnsLabel label = MdnsDnsNameFirstLabel(owner);
  if (label.data == NULL) {
    return NULL;
  }

  return MdnsDnsServiceContainerFind(self, label);
}

static void HandlePtr(MdnsDnsServiceContainer* self, const MdnsDnsRecord* record) {
  // Only the PTR records of the SHIP service name an instance of it
  if (!MdnsDnsNameEquals(&record->owner, self->service_name)
      || !MdnsDnsNameIsInstanceOf(&record->target, self->service_name)) {
    return;
  }

  // The instance name is the first label of the PTR target
  const MdnsDnsLabel label = MdnsDnsNameFirstLabel(&record->target);
  if (label.data == NULL) {
    return;
  }

  // An instance beyond the bound of the container, or without memory for it, is just not tracked
  if (MdnsDnsServiceContainerFind(self, label) == NULL) {
    MdnsDnsServiceContainerAdd(self, label);
  }
}

static void HandleSrv(MdnsDnsServiceContainer* self, const MdnsDnsRecord* record) {
  MdnsDnsService* const service = FindOwner(self, &record->owner);
  if (service != NULL) {
    MdnsDnsServiceSetSrv(service, &record->target, record->port);
  }
}

static void HandleTxt(MdnsDnsServiceContainer* self, const MdnsDnsRecord* record) {
  MdnsDnsService* const service = FindOwner(self, &record->owner);
  if (service != NULL) {
    MdnsDnsServiceSetTxt(service, record->data, record->data_len);
  }
}

// An A record is named after the SRV target host, not the instance, and several instances may share a host. Needs the
// host from the SRV record, otherwise the host address query asks for it later.
static void HandleA(MdnsDnsServiceContainer* self, const MdnsDnsRecord* record) {
  for (size_t i = 0; i < VectorGetSize(&self->items); i++) {
    MdnsDnsService* const service = (MdnsDnsService*)VectorGetElement(&self->items, i);
    if (MdnsDnsServiceHasHost(service, &record->owner)) {
      MdnsDnsServiceSetAddress(service, record->data);
    }
  }
}

void MdnsDnsServiceContainerParseResponse(MdnsDnsServiceContainer* self, const uint8_t* msg, size_t msg_len) {
  MdnsDnsRecordIterator it;
  MdnsDnsRecordIteratorConstruct(&it, msg, msg_len);

  for (; !MdnsDnsRecordIteratorIsDone(&it); MdnsDnsRecordIteratorNext(&it)) {
    const MdnsDnsRecord* const record = MdnsDnsRecordIteratorGet(&it);

    switch (record->type) {
      case kMdnsDnsRecordPtr: HandlePtr(self, record); break;
      case kMdnsDnsRecordSrv: HandleSrv(self, record); break;
      case kMdnsDnsRecordTxt: HandleTxt(self, record); break;
      case kMdnsDnsRecordA: HandleA(self, record); break;
    }
  }
}

bool MdnsDnsServiceContainerIsComplete(const MdnsDnsServiceContainer* self) {
  const size_t size = VectorGetSize(&self->items);
  if (size == 0) {
    return false;
  }

  for (size_t i = 0; i < size; i++) {
    const MdnsDnsService* const service = (const MdnsDnsService*)VectorGetElement(&self->items, i);
    if (self->is_txt_only ? !service->has_txt : !MdnsDnsServiceIsComplete(service)) {
      return false;
    }
  }

  return true;
}
