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
 * @brief A small EEBUS heat pump for FreeRTOS and lwIP, see eebus_app.h
 */

#include "eebus_app.h"

#include "platform_entropy.h"

#include "examples/freertos_lwip/app/cs_lpc_approver.h"
#include "examples/freertos_lwip/app/cs_lpc_listener.h"
#include "examples/freertos_lwip/app/mu_mpc_listener.h"
#include "src/common/array_util.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_malloc.h"
#include "src/service/api/service_reader_interface.h"
#include "src/service/service/eebus_service.h"
#include "src/ship/websocket/native/tls/mbedtls/tls_rng_mbedtls.h"
#include "src/spine/entity/entity_local.h"
#include "src/use_case/actor/cs/lpc/cs_lpc.h"
#include "src/use_case/actor/mu/mpc/mu_mpc.h"

// The data of the device as the peers see it: replace it with the data of the product
static const char kVendorCode[]   = "ExampleVendor";
static const char kDeviceBrand[]  = "ExampleBrand";
static const char kDeviceModel[]  = "HeatPump";
static const char kSerialNumber[] = "0001";
static const char kDeviceType[]   = "HeatGenerationSystem";
static const char kAlternateId[]  = "ExampleBrand-HeatPump-0001";

// "auto": the role of the SHIP connection, client or server, follows from the SKIs of the two devices
static const char kShipRole[] = "auto";

// How long a peer may stay silent before its heartbeat counts as lost. Set the value that the product needs.
static const uint32_t kHeartbeatTimeoutSeconds = 60;

static const ElectricalConnectionIdType kElectricalConnectionId = 0;

static const int8_t kScaleDefault = -2;

struct EebusApp {
  /** "Inherit" Service Reader: it has to be the first member, the service calls it with this address */
  ServiceReaderObject service_reader;

  /** true once this app has set the shared random number generator, so only then it may delete it */
  bool rng_owned;

  EebusServiceConfig* cfg;
  EebusServiceObject* service;
  CsLpListenerObject* cs_lpc_listener;
  CsLpUseCaseObject* cs_lpc;
  CsLpcApproverObject* cs_lpc_approver;
  MuMpcListenerObject* mu_mpc_listener;
  MuMpcUseCaseObject* mu_mpc;
};

#define EEBUS_APP(obj) ((EebusApp*)(obj))

static void Destruct(ServiceReaderObject* self);
static void OnRemoteSkiConnected(ServiceReaderObject* self, EebusServiceObject* service, const char* ski);
static void OnRemoteSkiDisconnected(ServiceReaderObject* self, EebusServiceObject* service, const char* ski);
static void OnRemoteServicesUpdate(ServiceReaderObject* self, EebusServiceObject* service, const Vector* entries);
static void OnShipIdUpdate(ServiceReaderObject* self, const char* ski, const char* shipd_id);
static void OnShipStateUpdate(ServiceReaderObject* self, const char* ski, SmeState state);
static bool IsWaitingForTrustAllowed(const ServiceReaderObject* self, const char* ski);
static void OnShipPairingAccepted(
    ServiceReaderObject* self,
    const char* trust_ship_id,
    const char* trust_fingerprint,
    const char* trust_curve
);
static void OnShipPairingEnabled(ServiceReaderObject* self, bool enabled);
static void OnPeerConnected(ServiceReaderObject* self, const ShipPeerIdentity* peer);

static const ServiceReaderInterface kEebusAppMethods = {
    .destruct                     = Destruct,
    .on_remote_ski_connected      = OnRemoteSkiConnected,
    .on_remote_ski_disconnected   = OnRemoteSkiDisconnected,
    .on_remote_services_update    = OnRemoteServicesUpdate,
    .on_ship_id_update            = OnShipIdUpdate,
    .on_ship_state_update         = OnShipStateUpdate,
    .is_waiting_for_trust_allowed = IsWaitingForTrustAllowed,
    .on_ship_pairing_accepted     = OnShipPairingAccepted,
    .on_ship_pairing_enabled      = OnShipPairingEnabled,
    .on_peer_connected            = OnPeerConnected,
};

static EebusError EebusAppConstruct(EebusApp* self);

EebusError EebusAppConstruct(EebusApp* self) {
  // Override "virtual functions table"
  SERVICE_READER_INTERFACE(self) = &kEebusAppMethods;

  self->rng_owned       = false;
  self->cfg             = NULL;
  self->service         = NULL;
  self->cs_lpc_listener = NULL;
  self->cs_lpc          = NULL;
  self->cs_lpc_approver = NULL;
  self->mu_mpc_listener = NULL;
  self->mu_mpc          = NULL;

  return kEebusErrorOk;
}

static EebusError AddLpc(EebusApp* self, EntityLocalObject* entity) {
  self->cs_lpc_listener = CsLpcListenerCreate();
  if (self->cs_lpc_listener == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  self->cs_lpc = CsLpcUseCaseCreate(entity, kElectricalConnectionId, self->cs_lpc_listener);
  if (self->cs_lpc == NULL) {
    return kEebusErrorInit;
  }

  // The approver accepts or declines a limit that a peer wants to write
  self->cs_lpc_approver = CsLpcApproverCreate(self->cs_lpc);
  if (self->cs_lpc_approver == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  CsLpSetWriteApprover(self->cs_lpc, self->cs_lpc_approver);
  return kEebusErrorOk;
}

static EebusError AddMpc(EebusApp* self, EntityLocalObject* entity) {
  // Only the total power: the other measurements of the use case are optional
  static const MuMpcConfig cfg = {
      .power_cfg = {
          .power_total_cfg = {.value_source = kMeasurementValueSourceTypeMeasuredValue},
      },
  };

  self->mu_mpc_listener = MuMpcListenerCreate();
  if (self->mu_mpc_listener == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  self->mu_mpc = MuMpcUseCaseCreate(entity, kElectricalConnectionId, &cfg, self->mu_mpc_listener);
  if (self->mu_mpc == NULL) {
    return kEebusErrorInit;
  }

  // The power until the first measurement: call EebusAppSetPowerTotal() from the task that measures the power of the
  // heat pump, every time it has a new value
  return EebusAppSetPowerTotal(self, 0);
}

static EebusError AddHeatPumpApplianceEntity(EebusApp* self, DeviceLocalObject* device_local) {
  uint32_t entity_ids[1] = {VectorGetSize(DEVICE_LOCAL_GET_ENTITIES(device_local))};

  EntityLocalObject* const entity = EntityLocalCreate(
      device_local,
      kEntityTypeTypeHeatPumpAppliance,
      entity_ids,
      ARRAY_SIZE(entity_ids),
      kHeartbeatTimeoutSeconds
  );
  if (entity == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  EebusError err = AddLpc(self, entity);
  if (err == kEebusErrorOk) {
    err = AddMpc(self, entity);
  }

  if (err != kEebusErrorOk) {
    EntityLocalDelete(entity);
    return err;
  }

  DEVICE_LOCAL_ADD_ENTITY(device_local, entity);
  return kEebusErrorOk;
}

static EebusError EebusAppStart(EebusApp* self, uint16_t port, TlsCertificateObject* tls_certificate) {
  if (tls_certificate == NULL) {
    return kEebusErrorInputArgument;
  }

  // The shared random number generator of the TLS code, seeded from the entropy source of the board. Setting it is not
  // thread-safe, so do it here, before the service creates any thread. Without it every TLS handshake fails.
  TlsRngObject* const rng = TlsRngMbedtlsCreate(mbedtls_platform_entropy_source);
  if (rng == NULL) {
    return kEebusErrorInit;
  }

  // On success the TLS code owns the generator and deletes it in TlsMbedtlsRngDeinit()
  if (TlsMbedtlsRngInit(rng) != 0) {
    TlsRngMbedtlsDelete(rng);
    return kEebusErrorInit;
  }

  self->rng_owned = true;

  self->cfg = EebusServiceConfigCreate(kVendorCode, kDeviceBrand, kDeviceModel, kSerialNumber, kDeviceType, port);
  if (self->cfg == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  EebusServiceConfigSetAlternateIdentifier(self->cfg, kAlternateId);

  self->service = EebusServiceCreate(self->cfg, kShipRole, tls_certificate, SERVICE_READER_OBJECT(self));
  if (self->service == NULL) {
    return kEebusErrorInit;
  }

  const EebusError err = AddHeatPumpApplianceEntity(self, EEBUS_SERVICE_GET_LOCAL_DEVICE(self->service));
  if (err != kEebusErrorOk) {
    return err;
  }

  // Starts the SHIP server, announces the service by mDNS and connects to the trusted peers it finds
  EEBUS_SERVICE_START(self->service);
  return kEebusErrorOk;
}

EebusApp* EebusAppOpen(uint16_t port, TlsCertificateObject* tls_certificate) {
  EebusApp* const app = (EebusApp*)EEBUS_MALLOC(sizeof(EebusApp));
  if (app == NULL) {
    return NULL;
  }

  const EebusError err = EebusAppConstruct(app);
  if (err != kEebusErrorOk) {
    EebusAppClose(app);
    return NULL;
  }

  if (EebusAppStart(app, port, tls_certificate) != kEebusErrorOk) {
    EebusAppClose(app);
    return NULL;
  }

  return app;
}

void EebusAppClose(EebusApp* app) {
  if (app != NULL) {
    SERVICE_READER_DESTRUCT(SERVICE_READER_OBJECT(app));
    EEBUS_FREE(app);
  }
}

void EebusAppRegisterRemoteSki(EebusApp* app, const char* ski) {
  EEBUS_SERVICE_REGISTER_REMOTE_SKI(app->service, ski, true);
}

void EebusAppUnregisterRemoteSki(EebusApp* app, const char* ski) {
  EEBUS_SERVICE_UNREGISTER_REMOTE_SKI(app->service, ski);
}

EebusError EebusAppSetPowerTotal(EebusApp* app, int32_t power_total) {
  const ScaledValue value = {.value = power_total, .scale = kScaleDefault};

  const EebusError err = MuMpcSetMeasurementDataCache(app->mu_mpc, kMpcPowerTotal, &value, NULL, NULL);
  if (err != kEebusErrorOk) {
    return err;
  }

  return MuMpcUpdate(app->mu_mpc);
}

void Destruct(ServiceReaderObject* self) {
  EebusApp* const app = EEBUS_APP(self);

  if (app->service != NULL) {
    EEBUS_SERVICE_STOP(app->service);
  }

  // The use cases unsubscribe from the device event manager of the service when they are deleted, so they have to go
  // before the service and its local device do
  if (app->mu_mpc != NULL) {
    UseCaseDelete(USE_CASE_OBJECT(app->mu_mpc));
    app->mu_mpc = NULL;
  }

  MuMpcListenerDelete(app->mu_mpc_listener);
  app->mu_mpc_listener = NULL;

  if (app->cs_lpc != NULL) {
    CsLpSetWriteApprover(app->cs_lpc, NULL);
  }

  CsLpcApproverDelete(app->cs_lpc_approver);
  app->cs_lpc_approver = NULL;

  if (app->cs_lpc != NULL) {
    UseCaseDelete(USE_CASE_OBJECT(app->cs_lpc));
    app->cs_lpc = NULL;
  }

  CsLpcListenerDelete(app->cs_lpc_listener);
  app->cs_lpc_listener = NULL;

  EebusServiceDelete(app->service);
  app->service = NULL;

  // The service was the last user of the generator. Do not touch a generator that another user set.
  if (app->rng_owned) {
    TlsMbedtlsRngDeinit();
    app->rng_owned = false;
  }

  EebusServiceConfigDelete(app->cfg);
  app->cfg = NULL;
}

// The callbacks run on the threads of the service: keep them short and hand the work over to another task. They are the
// place to tell the rest of the firmware, e.g. to show the state of a peer in a menu.

void OnRemoteSkiConnected(ServiceReaderObject* self, EebusServiceObject* service, const char* ski) {
  UNUSED(self);
  UNUSED(service);
  UNUSED(ski);

  // Client logic goes here: the connection to the trusted peer with this SKI is up
}

void OnRemoteSkiDisconnected(ServiceReaderObject* self, EebusServiceObject* service, const char* ski) {
  UNUSED(self);
  UNUSED(service);
  UNUSED(ski);

  // Client logic goes here: the connection to the peer with this SKI is down
}

void OnRemoteServicesUpdate(ServiceReaderObject* self, EebusServiceObject* service, const Vector* entries) {
  UNUSED(self);
  UNUSED(service);
  UNUSED(entries);

  // Client logic goes here: mDNS reported the EEBUS services that are currently found in the network. Use it to fill
  // the list of the peers that a user can pick from to trust one, see EebusAppRegisterRemoteSki().
}

void OnShipIdUpdate(ServiceReaderObject* self, const char* ski, const char* shipd_id) {
  UNUSED(self);
  UNUSED(ski);
  UNUSED(shipd_id);

  // Client logic goes here: the SHIP ID of the peer with this SKI is known, e.g. to show it next to the SKI
}

void OnShipStateUpdate(ServiceReaderObject* self, const char* ski, SmeState state) {
  UNUSED(self);
  UNUSED(ski);
  UNUSED(state);

  // Client logic goes here: the SHIP connection to the peer changed its state. The handshake is complete when the
  // state is kDataExchange.
}

static void OnShipPairingAccepted(
    ServiceReaderObject* self,
    const char* trust_ship_id,
    const char* trust_fingerprint,
    const char* trust_curve
) {
  UNUSED(self);
  UNUSED(trust_fingerprint);
  UNUSED(trust_curve);
  UNUSED(trust_ship_id);
}

static void OnShipPairingEnabled(ServiceReaderObject* self, bool enabled) {
  UNUSED(self);
  UNUSED(enabled);
}

static void OnPeerConnected(ServiceReaderObject* self, const ShipPeerIdentity* peer) {
  UNUSED(self);
  UNUSED(peer);
  // Client logic goes here when a peer finishes the SHIP handshake.
}

bool IsWaitingForTrustAllowed(const ServiceReaderObject* self, const char* ski) {
  UNUSED(self);
  UNUSED(ski);

  // Client logic goes here: a peer that is not trusted yet may wait for the user to trust it, e.g. by entering its SKI.
  // Return false to turn away a peer without waiting, e.g. while the device does not accept new peers.
  return true;
}
