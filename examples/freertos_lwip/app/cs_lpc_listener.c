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
 * @brief CS LPC Listener implementation
 */

#include "examples/freertos_lwip/app/cs_lpc_listener.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_date_time/eebus_date_time.h"
#include "src/common/eebus_malloc.h"
#include "src/use_case/api/cs_lp_listener_interface.h"
#include "src/use_case/model/scaled_value.h"

typedef struct CsLpcListener CsLpcListener;

struct CsLpcListener {
  /** Implements the CS LPC Listener Interface */
  CsLpListenerObject obj;
};

#define CS_LPC_LISTENER(obj) ((CsLpcListener*)(obj))

static void Destruct(CsLpListenerObject* self);
static void OnPowerLimitReceive(
    CsLpListenerObject* self,
    const ScaledValue* power_limit,
    const DurationType* duration,
    bool is_active
);
static void OnRemoteEgAdded(CsLpListenerObject* self, const EntityAddressType* entity_addr);
static void OnRemoteEgRemoved(CsLpListenerObject* self, const EntityAddressType* entity_addr);
static void OnFailsafePowerLimitReceive(CsLpListenerObject* self, const ScaledValue* power_limit);
static void OnFailsafeDurationReceive(CsLpListenerObject* self, const DurationType* duration);
static void OnHeartbeatReceive(CsLpListenerObject* self, uint64_t heartbeat_counter);

static const CsLpListenerInterface cs_lpc_listener_methods = {
    .destruct                        = Destruct,
    .on_remote_eg_added              = OnRemoteEgAdded,
    .on_remote_eg_removed            = OnRemoteEgRemoved,
    .on_power_limit_receive          = OnPowerLimitReceive,
    .on_failsafe_power_limit_receive = OnFailsafePowerLimitReceive,
    .on_failsafe_duration_receive    = OnFailsafeDurationReceive,
    .on_heartbeat_receive            = OnHeartbeatReceive,
};

static EebusError CsLpcListenerConstruct(CsLpcListener* self);

EebusError CsLpcListenerConstruct(CsLpcListener* self) {
  // Override "virtual functions table"
  CS_LP_LISTENER_INTERFACE(self) = &cs_lpc_listener_methods;

  return kEebusErrorOk;
}

CsLpListenerObject* CsLpcListenerCreate(void) {
  CsLpcListener* const cs_lpc_listener = (CsLpcListener*)EEBUS_MALLOC(sizeof(CsLpcListener));
  if (cs_lpc_listener == NULL) {
    return NULL;
  }

  if (CsLpcListenerConstruct(cs_lpc_listener) != kEebusErrorOk) {
    CsLpcListenerDelete(CS_LP_LISTENER_OBJECT(cs_lpc_listener));
    return NULL;
  }

  return CS_LP_LISTENER_OBJECT(cs_lpc_listener);
}

void Destruct(CsLpListenerObject* self) {
  UNUSED(self);

  // Nothing to be deallocated yet
}

void OnPowerLimitReceive(
    CsLpListenerObject* self,
    const ScaledValue* power_limit,
    const EebusDuration* duration,
    bool is_active
) {
  UNUSED(self);
  UNUSED(power_limit);
  UNUSED(duration);
  UNUSED(is_active);

  // Client logic goes here: the Energy Guard sent a limit for the power that the device consumes. Convert the limit to
  // watts with ScaledValueToDouble() and the duration to seconds with EebusDurationToSeconds(), check them with
  // CsLpIsLimitValid(), and apply the limit to the control of the device if is_active is true, or lift it otherwise.
  // This runs on a thread of the service, so keep it short and hand the work over to the control task.
}

void OnFailsafePowerLimitReceive(CsLpListenerObject* self, const ScaledValue* power_limit) {
  UNUSED(self);
  UNUSED(power_limit);

  // Client logic goes here: the Energy Guard sent the failsafe power limit, which the device has to apply while the
  // heartbeat of the Energy Guard is missing. Store it where the failsafe handling of the device can read it.
}

void OnFailsafeDurationReceive(CsLpListenerObject* self, const DurationType* duration) {
  UNUSED(self);
  UNUSED(duration);

  // Client logic goes here: the Energy Guard sent the minimum time that the device stays in the failsafe state after
  // the heartbeat was lost. Store it together with the failsafe power limit.
}

void OnRemoteEgAdded(CsLpListenerObject* self, const EntityAddressType* entity_addr) {
  UNUSED(self);
  UNUSED(entity_addr);

  // Client logic goes here: an Energy Guard is now connected, e.g. tell the rest of the firmware that limits can come
  // from it.
}

void OnRemoteEgRemoved(CsLpListenerObject* self, const EntityAddressType* entity_addr) {
  UNUSED(self);
  UNUSED(entity_addr);

  // Client logic goes here: the Energy Guard is gone, e.g. go back to the behaviour of the device without a limit.
}

void OnHeartbeatReceive(CsLpListenerObject* self, uint64_t heartbeat_counter) {
  UNUSED(self);
  UNUSED(heartbeat_counter);

  // Client logic goes here: the Energy Guard is alive, e.g. show it in the user interface. The counter increases with
  // every heartbeat.
}
