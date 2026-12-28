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
 * @brief Service interface declarations
 */

#ifndef SRC_SERVICE_API_EEBUS_SERVICE_INTERFACE_H_
#define SRC_SERVICE_API_EEBUS_SERVICE_INTERFACE_H_

#include <stdint.h>

#include "src/common/service_details.h"
#include "src/service/api/eebus_service_config.h"
#include "src/ship/api/ship_node_reader_interface.h"
#include "src/ship/api/ship_pairing_interface.h"
#include "src/spine/api/device_local_interface.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/** @brief Pairing evaluator state, separate from whether a secret is configured. */
typedef struct {
  bool is_add_cu_activated;
  bool has_trusted_peer;
} EebusServiceShipPairingStatus;

/**
 * @brief Service Interface
 * (Service "virtual functions table" declaration)
 */
typedef struct EebusServiceInterface EebusServiceInterface;

/**
 * @brief Service Object type definition
 * ("abstract class", has no members but only pointer to
 * "virtual functions table")
 */
typedef struct EebusServiceObject EebusServiceObject;

/**
 * @brief Service Interface Structure
 */
struct EebusServiceInterface {
  /** Extends DeviceInterface */
  ShipNodeReaderInterface ship_node_reader_interface;

  void (*start)(EebusServiceObject* self);
  void (*stop)(EebusServiceObject* self);
  const ServiceDetails* (*get_local_service)(const EebusServiceObject* self);
  DeviceLocalObject* (*get_local_device)(const EebusServiceObject* self);
  const ConnectionState* (*get_connection_state_with_ski)(const EebusServiceObject* self, const char* ski);
  const ServiceDetails* (*get_remote_service_details_with_ski)(const EebusServiceObject* self, const char* ski);
  void (*register_remote_ski)(EebusServiceObject* self, const char* ski, bool enable);
  void (*unregister_remote_ski)(EebusServiceObject* self, const char* ski);
  void (*cancel_pairing_with_ski)(EebusServiceObject* self, const char* ski);
  void (*approve_pending_handshake_with_ski)(EebusServiceObject* self, const char* ski);
  uint32_t (*get_pending_waiting_ms_with_ski)(EebusServiceObject* self, const char* ski);
  void (*set_pairing_possible)(EebusServiceObject* self, bool is_pairing_possible);
  const char* (*get_local_ski)(EebusServiceObject* self);

  /** @brief Copies the replay buffer for persistence; false if pairing is unavailable. */
  bool (*get_ship_pairing_ring_buffer)(EebusServiceObject* self, ShipPairingRingBuffer* ring_buffer);
  /** @brief Restores the persisted replay buffer; false if pairing is unavailable. */
  bool (*set_ship_pairing_ring_buffer)(EebusServiceObject* self, const ShipPairingRingBuffer* ring_buffer);
  /** @brief Sets the pairing secret, or clears it with NULL and zero; false if unavailable. */
  bool (*set_ship_pairing_secret)(EebusServiceObject* self, const uint8_t* secret, size_t secret_size);
  /** @brief Reports whether a secret is set and addCu requests are being processed. */
  bool (*is_ship_pairing_enabled)(EebusServiceObject* self);
  /** @brief Reactivates addCu processing if needed; false if pairing is unavailable. */
  bool (*activate_ship_pairing_add_cu)(EebusServiceObject* self);
  /** @brief Stops addCu processing; false if pairing is unavailable. */
  bool (*deactivate_ship_pairing_add_cu)(EebusServiceObject* self);
  /** @brief Sets the trusted fingerprint, or revokes it with NULL. */
  void (*register_remote_fingerprint)(EebusServiceObject* self, const char* fingerprint);
  /** @brief Configures a trusted fingerprint and its SHIP discovery identity. */
  EebusError (*register_remote_fingerprint_with_ship_id)(
      EebusServiceObject* self,
      const char* ship_id,
      const char* fingerprint
  );
  /** @brief Stops trusting a peer configured with register_remote_fingerprint_with_ship_id(). */
  EebusError (*unregister_remote_fingerprint_with_ship_id)(
      EebusServiceObject* self,
      const char* ship_id,
      const char* fingerprint
  );
  /** @brief Restores pairing-derived trust using the separately persisted peer identity. */
  EebusError (*restore_ship_pairing_peer)(EebusServiceObject* self, const char* ship_id, const char* fingerprint);
  /** @brief Reads evaluator state; false if pairing is unavailable. */
  bool (*get_ship_pairing_status)(EebusServiceObject* self, EebusServiceShipPairingStatus* status);
  /** @brief Announces a pairing request, or withdraws it with NULL; returns the node's result. */
  EebusError (*announce_ship_pairing_request)(EebusServiceObject* self, const ShipPairingEntry* entry);
};

/**
 * @brief EEBUS Service Object Structure
 */
struct EebusServiceObject {
  const EebusServiceInterface* interface_;
};

/**
 * @brief EEBUS Service pointer typecast
 */
#define EEBUS_SERVICE_OBJECT(obj) ((EebusServiceObject*)(obj))

/**
 * @brief EEBUS Service Interface class pointer typecast
 */
#define EEBUS_SERVICE_INTERFACE(obj) (EEBUS_SERVICE_OBJECT(obj)->interface_)

/**
 * @brief EEBUS Service Start caller definition
 */
#define EEBUS_SERVICE_START(obj) (EEBUS_SERVICE_INTERFACE(obj)->start(obj))

/**
 * @brief EEBUS Service Stop caller definition
 */
#define EEBUS_SERVICE_STOP(obj) (EEBUS_SERVICE_INTERFACE(obj)->stop(obj))

/**
 * @brief EEBUS Service Get Local Service caller definition
 */
#define EEBUS_SERVICE_GET_LOCAL_SERVICE(obj) (EEBUS_SERVICE_INTERFACE(obj)->get_local_service(obj))

/**
 * @brief EEBUS Service Get Local Device caller definition
 */
#define EEBUS_SERVICE_GET_LOCAL_DEVICE(obj) (EEBUS_SERVICE_INTERFACE(obj)->get_local_device(obj))

/**
 * @brief EEBUS Service Get Connection State With Ski caller definition
 */
#define EEBUS_SERVICE_GET_CONNECTION_STATE_WITH_SKI(obj, ski) \
  (EEBUS_SERVICE_INTERFACE(obj)->get_connection_state_with_ski(obj, ski))

/**
 * @brief EEBUS Service Get Remote Service Details With Ski caller definition
 */
#define EEBUS_SERVICE_GET_REMOTE_SERVICE_DETAILS_WITH_SKI(obj, ski) \
  (EEBUS_SERVICE_INTERFACE(obj)->get_remote_service_details_with_ski(obj, ski))

/**
 * @brief EEBUS Service Register Remote Ski caller definition
 */
#define EEBUS_SERVICE_REGISTER_REMOTE_SKI(obj, ski, enable) \
  (EEBUS_SERVICE_INTERFACE(obj)->register_remote_ski(obj, ski, enable))

/**
 * @brief EEBUS Service Unregister Remote Ski caller definition
 */
#define EEBUS_SERVICE_UNREGISTER_REMOTE_SKI(obj, ski) (EEBUS_SERVICE_INTERFACE(obj)->unregister_remote_ski(obj, ski))

/**
 * @brief EEBUS Service Cancel Pairing With Ski caller definition
 */
#define EEBUS_SERVICE_CANCEL_PAIRING_WITH_SKI(obj, ski) \
  (EEBUS_SERVICE_INTERFACE(obj)->cancel_pairing_with_ski(obj, ski))

/**
 * @brief EEBUS Service Approve Pending Handshake With Ski caller definition
 */
#define EEBUS_SERVICE_APPROVE_PENDING_HANDSHAKE_WITH_SKI(obj, ski) \
  (EEBUS_SERVICE_INTERFACE(obj)->approve_pending_handshake_with_ski(obj, ski))

/**
 * @brief EEBUS Service Get Pending Waiting Ms With Ski caller definition
 */
#define EEBUS_SERVICE_GET_PENDING_WAITING_MS_WITH_SKI(obj, ski) \
  (EEBUS_SERVICE_INTERFACE(obj)->get_pending_waiting_ms_with_ski(obj, ski))

/**
 * @brief EEBUS Service Set Pairing Possible caller definition
 */
#define EEBUS_SERVICE_SET_PAIRING_POSSIBLE(obj, is_pairing_possible) \
  (EEBUS_SERVICE_INTERFACE(obj)->set_pairing_possible(obj, is_pairing_possible))

/**
 * @brief EEBUS Service Get Local Ski caller definition
 */
#define EEBUS_SERVICE_GET_LOCAL_SKI(obj) (EEBUS_SERVICE_INTERFACE(obj)->get_local_ski(obj))

/** @brief GetShipPairingRingBuffer caller definition */
#define EEBUS_SERVICE_GET_SHIP_PAIRING_RING_BUFFER(obj, ring_buffer) \
  (EEBUS_SERVICE_INTERFACE(obj)->get_ship_pairing_ring_buffer(obj, ring_buffer))

/** @brief SetShipPairingRingBuffer caller definition */
#define EEBUS_SERVICE_SET_SHIP_PAIRING_RING_BUFFER(obj, ring_buffer) \
  (EEBUS_SERVICE_INTERFACE(obj)->set_ship_pairing_ring_buffer(obj, ring_buffer))

/** @brief SetShipPairingSecret caller definition */
#define EEBUS_SERVICE_SET_SHIP_PAIRING_SECRET(obj, secret, secret_size) \
  (EEBUS_SERVICE_INTERFACE(obj)->set_ship_pairing_secret(obj, secret, secret_size))

/** @brief IsShipPairingEnabled caller definition */
#define EEBUS_SERVICE_IS_SHIP_PAIRING_ENABLED(obj) (EEBUS_SERVICE_INTERFACE(obj)->is_ship_pairing_enabled(obj))

/** @brief ActivateShipPairingAddCu caller definition */
#define EEBUS_SERVICE_ACTIVATE_SHIP_PAIRING_ADD_CU(obj) \
  (EEBUS_SERVICE_INTERFACE(obj)->activate_ship_pairing_add_cu(obj))

/** @brief DeactivateShipPairingAddCu caller definition */
#define EEBUS_SERVICE_DEACTIVATE_SHIP_PAIRING_ADD_CU(obj) \
  (EEBUS_SERVICE_INTERFACE(obj)->deactivate_ship_pairing_add_cu(obj))

/** @brief RegisterRemoteFingerprint caller definition */
#define EEBUS_SERVICE_REGISTER_REMOTE_FINGERPRINT(obj, fingerprint) \
  (EEBUS_SERVICE_INTERFACE(obj)->register_remote_fingerprint(obj, fingerprint))

/** @brief RegisterRemoteFingerprintWithShipId caller definition */
#define EEBUS_SERVICE_REGISTER_REMOTE_FINGERPRINT_WITH_SHIP_ID(obj, ship_id, fingerprint) \
  (EEBUS_SERVICE_INTERFACE(obj)->register_remote_fingerprint_with_ship_id(obj, ship_id, fingerprint))

/** @brief UnregisterRemoteFingerprintWithShipId caller definition */
#define EEBUS_SERVICE_UNREGISTER_REMOTE_FINGERPRINT_WITH_SHIP_ID(obj, ship_id, fingerprint) \
  (EEBUS_SERVICE_INTERFACE(obj)->unregister_remote_fingerprint_with_ship_id(obj, ship_id, fingerprint))

/** @brief RestoreShipPairingPeer caller definition */
#define EEBUS_SERVICE_RESTORE_SHIP_PAIRING_PEER(obj, ship_id, fingerprint) \
  (EEBUS_SERVICE_INTERFACE(obj)->restore_ship_pairing_peer(obj, ship_id, fingerprint))

/** @brief GetShipPairingStatus caller definition */
#define EEBUS_SERVICE_GET_SHIP_PAIRING_STATUS(obj, status) \
  (EEBUS_SERVICE_INTERFACE(obj)->get_ship_pairing_status(obj, status))

/** @brief AnnounceShipPairingRequest caller definition */
#define EEBUS_SERVICE_ANNOUNCE_SHIP_PAIRING_REQUEST(obj, entry) \
  (EEBUS_SERVICE_INTERFACE(obj)->announce_ship_pairing_request(obj, entry))

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SERVICE_API_EEBUS_SERVICE_INTERFACE_H_
