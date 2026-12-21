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

#include <stdbool.h>
#include <string.h>

#include "node_connection.h"
#include "node_connection_container.h"
#include "node_connection_internal.h"
#include "ship_node_internal.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_device_info.h"
#include "src/common/eebus_malloc.h"
#include "src/common/eebus_mutex/eebus_mutex.h"
#include "src/common/eebus_queue/eebus_queue.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/common/service_details.h"
#include "src/common/string_util.h"
#include "src/common/vector.h"
#include "src/ship/api/http_server_interface.h"
#include "src/ship/api/ship_node_interface.h"
#include "src/ship/api/ship_node_reader_interface.h"
#include "src/ship/api/ship_peer_identity.h"
#include "src/ship/api/tls_certificate_interface.h"
#include "src/ship/mdns/ship_mdns.h"
#include "src/ship/ship_connection/ship_connection.h"
#include "src/ship/ship_connection/ship_connection_trust.h"
#include "src/ship/websocket/http_server.h"
#include "src/ship/websocket/websocket.h"
#include "src/ship/websocket/websocket_client_creator.h"

/** Stack size of the ship node connection thread in bytes, can be overridden with a compile definition */
#ifndef EEBUS_SHIP_NODE_STACK_SIZE
#define EEBUS_SHIP_NODE_STACK_SIZE (4 * 1024)
#endif

/** Set SHIP_NODE_DEBUG 1 to enable debug prints */
#ifndef SHIP_NODE_DEBUG
#define SHIP_NODE_DEBUG 0
#endif

/** Ship node debug printf(), enabled whith SHIP_NODE_DEBUG = 1 */
#if SHIP_NODE_DEBUG
#define SHIP_NODE_DEBUG_PRINTF(fmt, ...) DebugPrintf(fmt, ##__VA_ARGS__)
#else
#define SHIP_NODE_DEBUG_PRINTF(fmt, ...)
#endif  // SHIP_NODE_DEBUG

enum ShipNodeQueueMsgType {
  kShipNodeQueueMsgTypeCancel,
  kShipNodeQueueMsgTypeMdnsEntriesFound,
  kShipNodeQueueMsgTypeShipConnectionClosed,
  kShipNodeQueueMsgTypeShipUnregisterSki,
  kShipNodeQueueMsgTypeShipRegisterSki,
  kShipNodeQueueMsgTypeShipCancelPairingSki,
  kShipNodeQueueMsgTypeRetryConnectionForSki,
  kShipNodeQueueMsgTypePromoteFingerprint,
  kShipNodeQueueMsgTypeApprovePendingSki,
  kShipNodeQueueMsgTypeRevokePairingFingerprint,
  kShipNodeQueueMsgTypeUnregisterFingerprint,
};

typedef enum ShipNodeQueueMsgType ShipNodeQueueMsgType;

/** How registration of a peer's certificate fingerprint was authorized. */
typedef enum {
  kPeerTrustConfigured,
  kPeerTrustFromPairingRequest,
} PeerTrustSource;

typedef struct ShipNodeQueueMessage ShipNodeQueueMessage;

struct ShipNodeQueueMessage {
  ShipNodeQueueMsgType type;
  ShipConnectionObject* ship_connection;
  bool had_error;
  bool is_trusted;
  char* ski;
  char* ship_id;
  char* fingerprint;
  uint64_t approval_id;
};

static void Destruct(InfoProviderObject* self);
static bool IsRemoteServiceForSkiPaired(InfoProviderObject* self, const char* ski);
static bool ShipNodeAcceptPendingTrust(ShipConnectionObject* sc, uint64_t approval_id, void* ctx);
static void ShipNodeDiscardPendingTrust(ShipNode* self, ShipConnectionObject* sc, uint64_t approval_id);
static void HandleConnectionClosed(InfoProviderObject* self, ShipConnectionObject* sc, bool had_error);
static void ReportServiceShipId(InfoProviderObject* self, const char* service_id, const char* ship_id);
static bool IsWaitingForTrustAllowed(InfoProviderObject* self, const char* ski);
static void HandleShipStateUpdate(InfoProviderObject* self, const char* ski, SmeState state, const char* err);
static DataReaderObject* SetupRemoteDevice(InfoProviderObject* self, const char* ski, DataWriterObject* data_writer);
static void Start(ShipNodeObject* self);
static void Stop(ShipNodeObject* self);
static void RegisterRemoteSki(ShipNodeObject* self, const char* ski, bool is_trusted);
static void RegisterRemoteFingerprint(ShipNodeObject* self, const char* fingerprint);
static EebusError
RegisterRemoteFingerprintWithShipId(ShipNodeObject* self, const char* ship_id, const char* fingerprint);
static EebusError
ShipNodeRegisterPeerTrust(ShipNode* self, const char* ship_id, const char* fingerprint, PeerTrustSource trust_source);
static EebusError
UnregisterRemoteFingerprintWithShipId(ShipNodeObject* self, const char* ship_id, const char* fingerprint);
static void ShipNodeUnregisterFingerprint(ShipNode* self, const char* ship_id, const char* fingerprint);
static EebusError RestoreShipPairingPeer(ShipNodeObject* self, const char* ship_id, const char* fingerprint);
static ShipPairingObject* GetShipPairing(ShipNodeObject* self);
static EebusError AnnounceShipPairingRequest(ShipNodeObject* self, const ShipPairingEntry* entry);
static void ShipNodeOnPairingEntriesFoundCallback(Vector* found_entries, void* ctx);
static void ShipNodeOnPairingEnabledCallback(bool enabled, void* ctx);
static bool ShipNodeIsPairingMessageExchangeAvailable(void* ctx);
static void UnregisterRemoteSki(ShipNodeObject* self, const char* ski);
static void CancelPairingWithSki(ShipNodeObject* self, const char* ski);
static void ApprovePendingHandshakeWithSki(ShipNodeObject* self, const char* ski);
static uint32_t GetPendingWaitingMsWithSki(ShipNodeObject* self, const char* ski);
static void ShipNodeUnregisterSki(ShipNodeObject* self, const char* ski);
static void ShipNodeCancelPairingSki(ShipNodeObject* self, const char* ski);
static void ShipNodeRegisterSki(ShipNodeObject* self, const char* ski, bool is_trusted);
static void ShipNodePromoteFingerprint(ShipNode* self);
static void ShipNodeRevokePairingFingerprint(ShipNode* self, const char* fingerprint);

static const ShipNodeInterface ship_node_methods = {
    .info_provider_interface = {
        .destruct                         = Destruct,
        .is_remote_service_for_ski_paired = IsRemoteServiceForSkiPaired,
        .handle_connection_closed         = HandleConnectionClosed,
        .report_service_ship_id           = ReportServiceShipId,
        .is_waiting_for_trust_allowed     = IsWaitingForTrustAllowed,
        .handle_ship_state_update         = HandleShipStateUpdate,
        .setup_remote_device              = SetupRemoteDevice,
    },

    .start                                      = Start,
    .stop                                       = Stop,
    .register_remote_ski                        = RegisterRemoteSki,
    .unregister_remote_ski                      = UnregisterRemoteSki,
    .cancel_pairing_with_ski                    = CancelPairingWithSki,
    .approve_pending_handshake_with_ski         = ApprovePendingHandshakeWithSki,
    .get_pending_waiting_ms_with_ski            = GetPendingWaitingMsWithSki,
    .register_remote_fingerprint                = RegisterRemoteFingerprint,
    .get_ship_pairing                           = GetShipPairing,
    .announce_ship_pairing_request              = AnnounceShipPairingRequest,
    .register_remote_fingerprint_with_ship_id   = RegisterRemoteFingerprintWithShipId,
    .unregister_remote_fingerprint_with_ship_id = UnregisterRemoteFingerprintWithShipId,
    .restore_ship_pairing_peer                  = RestoreShipPairingPeer,
};

static void ShipNodeConstruct(
    ShipNode* self,
    const char* ski,
    const char* role,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    const TlsCertificateObject* tsl_certificate,
    ShipNodeReaderObject* ship_node_reader,
    ServiceDetails* local_service_details,
    EebusTrustMode trust_mode
);

static void ShipNodeOnMdnsEntriesFoundCallback(Vector* found_entries, void* ctx);
static bool SkiMatches(const char* ski_a, const char* ski_b);
static void CloseShipConnection(ShipNode* self, ShipConnectionObject* sc, bool had_error);
static bool ShipNodeFindServiceForPeer(ShipNode* self, NodeConnectionObject* nc, MdnsEntry* found_entry);
static void ShipNodeConnectToPendingSki(ShipNode* self, const char* ski);
static void ShipNodeConnectToAllPendingSkis(ShipNode* self);
static void* ShipNodeConnectionLoop(void* ctx);
static int
ShipNodeDecideSimopen(ShipNode* sn, NodeConnectionObject* nc, const char* ski, ShipConnectionObject** replaced);
static int ShipNodeDecideIncomingConnection(
    ShipNode* sn,
    NodeConnectionObject* nc,
    const char* ski,
    WebsocketCreatorObject* websocket_creator,
    ShipConnectionObject** replaced,
    bool* replaced_established
);
static int
ShipNodeOnWebsocketServerConnectionCallback(const char* ski, WebsocketCreatorObject* websocket_creator, void* ctx);
static bool ShipNodeIsClientSupported(ShipNode* self);
static bool ShipNodeIsServerSupported(ShipNode* self);
static void ShipNodeRetryTimerCallback(void* ctx);

static void ShipNodeQueueMsgDeallocator(void* msg) {
  if (msg == NULL) {
    return;
  }

  ShipNodeQueueMessage* queue_msg = (ShipNodeQueueMessage*)msg;
  StringDelete(queue_msg->ski);
  queue_msg->ski = NULL;
  StringDelete(queue_msg->ship_id);
  queue_msg->ship_id = NULL;
  StringDelete(queue_msg->fingerprint);
  queue_msg->fingerprint = NULL;
}

static void ShipNodePostConnectionClose(ShipNode* sn, ShipConnectionObject* sc, bool had_error) {
  ShipNodeQueueMessage queue_msg = {
      .type            = kShipNodeQueueMsgTypeShipConnectionClosed,
      .ship_connection = sc,
      .had_error       = had_error,
      .ski             = NULL,
  };
  EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
}

static void ShipNodeRetryTimerCallback(void* ctx) {
  NodeConnectionObject* const nc = (NodeConnectionObject*)ctx;

  ShipNode* const sn = NODE_CONNECTION_GET_OWNER(nc);
  if (sn->cancel) {
    return;
  }

  ShipNodeQueueMessage queue_msg = {
      .type            = kShipNodeQueueMsgTypeRetryConnectionForSki,
      .ship_connection = NULL,
      .had_error       = false,
      .ski             = StringCopy(NODE_CONNECTION_GET_SKI(nc)),
  };
  EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
}

// Counts (started) or uncounts (not started) an inbound handshake for the connection of the SKI. While one runs, our
// own outbound attempts to the same SKI are held back: the peer's connection will most likely be the one that is used,
// and dialling it in parallel only creates a simultaneous open that costs the CPU and gets one of them dropped.
// Returns whether the SKI has a connection.
static bool ShipNodeUpdateInboundHandshake(ShipNode* sn, const char* ski, bool started) {
  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* const nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  if (nc != NULL) {
    NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc, started);
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  SHIP_NODE_DEBUG_PRINTF("%s(), inbound handshake from %.8s %s\n", __func__, ski, started ? "started" : "ended");
  return nc != NULL;
}

// An inbound attempt failed: a dial that was held back for it must not be lost
static void ShipNodeOnInboundHandshakeFailed(ShipNode* sn, const char* ski) {
  if (ShipNodeUpdateInboundHandshake(sn, ski, false) && !sn->cancel) {
    ShipNodeQueueMessage queue_msg = {
        .type            = kShipNodeQueueMsgTypeRetryConnectionForSki,
        .ship_connection = NULL,
        .had_error       = false,
        .ski             = StringCopy(ski),
    };
    EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
  }
}

// An unknown peer is refused: no connection exists for it, it is not recognised by the current pairing, and neither the
// trust mode nor an open pairing admits it. Must be called with the mutex held
static bool
ShipNodeIsUnknownPeerRefused(ShipNode* sn, const NodeConnectionObject* nc, bool recognised, const char* ski) {
  return (nc == NULL) && !recognised && (sn->trust_mode != kEebusTrustModePostTrust)
         && !INFO_PROVIDER_IS_WAITING_FOR_TRUST_ALLOWED(sn, ski);
}

// Copies the fingerprint of the certificate that the connecting peer presented into buf, see
// HTTP_SERVER_GET_PEER_FINGERPRINT(). Returns buf, or NULL if the server does not know the fingerprint.
static const char* ShipNodeGetPeerFingerprint(const ShipNode* sn, const char* ski, char* buf, size_t buf_size) {
  return HTTP_SERVER_GET_PEER_FINGERPRINT(sn->http_server, ski, buf, buf_size) ? buf : NULL;
}

// Decides at the certificate of the peer, in the middle of the TLS handshake, whether to refuse it, so that the rest of
// the handshake is not spent on it. The SKI is not yet proven to belong to the peer, so only refusals are taken here,
// never an acceptance, and none that changes more than the yield count: an unknown peer, and the yield of a
// simultaneous open (the same decision as in ShipNodeDecideSimopen(), which counts it the same way). The rest, like
// replacing our own client, waits for ShipNodeDecideIncomingConnection()
static bool ShipNodeIsPeerRefusedEarly(ShipNode* sn, const char* ski) {
  if (sn->cancel) {
    return true;
  }

  EEBUS_MUTEX_LOCK(sn->mutex);

  char fingerprint_buf[HTTP_SERVER_PEER_FINGERPRINT_SIZE];
  const char* const peer_fingerprint = ShipNodeGetPeerFingerprint(sn, ski, fingerprint_buf, sizeof(fingerprint_buf));

  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  if (nc == NULL) {
    nc = NODE_CONNECTION_CONTAINER_FIND_WITH_FINGERPRINT(sn->connections, peer_fingerprint);
  }

  const bool recognised   = ShipNodeFingerprintMatches(peer_fingerprint, sn->remote_fingerprint);
  const bool is_unknown   = ShipNodeIsUnknownPeerRefused(sn, nc, recognised, ski);
  const char* const local = ServiceDetailsGetSki(sn->local_service_details);
  const bool is_yield     = (nc != NULL) && NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc)
                        && (StringCompareIgnoreCase(local, ski) < 0) && NODE_CONNECTION_SHOULD_YIELD(nc);

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  return is_unknown || is_yield;
}

static int ShipNodeOnWebsocketServerEvent(
    WebsocketServerEvent event,
    const char* ski,
    WebsocketCreatorObject* websocket_creator,
    void* ctx
) {
  ShipNode* const sn = (ShipNode*)ctx;

  switch (event) {
    case kWebsocketServerEventHandshakeStarted:
      // Counted first: a refused handshake ends with kWebsocketServerEventHandshakeFailed, which uncounts it
      ShipNodeUpdateInboundHandshake(sn, ski, true);
      return ShipNodeIsPeerRefusedEarly(sn, ski) ? -1 : 0;

    case kWebsocketServerEventHandshakeFailed: ShipNodeOnInboundHandshakeFailed(sn, ski); return 0;

    case kWebsocketServerEventEstablished:
      // The connection decision below replaces the held back dial, so no retry is needed
      ShipNodeUpdateInboundHandshake(sn, ski, false);
      return ShipNodeOnWebsocketServerConnectionCallback(ski, websocket_creator, ctx);
  }

  return -1;
}

void ShipNodeConstruct(
    ShipNode* self,
    const char* ski,
    const char* role,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    const TlsCertificateObject* tsl_certificate,
    ShipNodeReaderObject* ship_node_reader,
    ServiceDetails* local_service_details,
    EebusTrustMode trust_mode
) {
  // Override "virtual function table"
  SHIP_NODE_INTERFACE(self) = &ship_node_methods;

  self->mdns = ShipMdnsCreate(ski, device_info, service_name, port, ShipNodeOnMdnsEntriesFoundCallback, self);

  static const size_t kQueueMaxMsg = 20;

  self->msg_queue = EebusQueueCreate(kQueueMaxMsg, sizeof(ShipNodeQueueMessage), ShipNodeQueueMsgDeallocator);

  self->mdns_entries          = VectorCreateWithDeallocator(MdnsEntryDeallocator);
  self->mutex                 = EebusMutexCreate();
  self->search_for_remote_ski = false;
  self->cancel                = false;
  self->next_approval_id      = 0;
  self->connection_thread     = NULL;

  self->connections           = NodeConnectionContainerCreate();
  self->trust_mode            = trust_mode;
  self->remote_fingerprint    = NULL;
  self->ship_node_reader      = ship_node_reader;
  self->tsl_certificate       = tsl_certificate;
  self->local_service_details = local_service_details;

  self->ship_pairing = ShipPairingCreate(local_service_details->ship_id, tsl_certificate);
  if (self->ship_pairing != NULL) {
    SHIP_PAIRING_SET_ENABLED_CALLBACK(self->ship_pairing, ShipNodeOnPairingEnabledCallback, self);
    SHIP_PAIRING_SET_MESSAGE_EXCHANGE_STATUS_CALLBACK(
        self->ship_pairing,
        ShipNodeIsPairingMessageExchangeAvailable,
        self
    );
  }

  self->http_server = HttpServerCreate(port, tsl_certificate, ShipNodeOnWebsocketServerEvent, self);

  if (strcmp(role, "server") == 0) {
    self->role = kShipRoleServer;
  } else if (strcmp(role, "client") == 0) {
    self->role = kShipRoleClient;
  } else {
    self->role = kShipRoleAuto;
  }
}

ShipNodeObject* ShipNodeCreate(
    const char* ski,
    const char* role,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    const TlsCertificateObject* tls_certificate,
    ShipNodeReaderObject* ship_node_reader,
    ServiceDetails* local_service_details,
    EebusTrustMode trust_mode
) {
  ShipNode* const sn = (ShipNode*)EEBUS_MALLOC(sizeof(ShipNode));

  ShipNodeConstruct(
      sn,
      ski,
      role,
      device_info,
      service_name,
      port,
      tls_certificate,
      ship_node_reader,
      local_service_details,
      trust_mode
  );

  return SHIP_NODE_OBJECT(sn);
}

void Destruct(InfoProviderObject* self) {
  ShipNode* const sn = SHIP_NODE(self);

  SHIP_NODE_DEBUG_PRINTF("ShipNode::%s(): begin\n", __func__);

  ShipPairingDelete(sn->ship_pairing);
  sn->ship_pairing = NULL;
  StringDelete(sn->remote_fingerprint);
  sn->remote_fingerprint = NULL;

  if (sn->mdns != NULL) {
    SHIP_MDNS_DESTRUCT(sn->mdns);
    EEBUS_FREE(sn->mdns);
    sn->mdns = NULL;
  }

  if (sn->mdns_entries != NULL) {
    VectorFreeElements(sn->mdns_entries);
    VectorDestruct(sn->mdns_entries);
    EEBUS_FREE(sn->mdns_entries);
    sn->mdns_entries = NULL;
  }

  // Stop and delete every active connection before releasing the table
  for (size_t i = 0; i < NODE_CONNECTION_CONTAINER_GET_SIZE(sn->connections); ++i) {
    NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(sn->connections, i);
    ShipConnectionObject* sc = NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc);
    if (sc != NULL) {
      SHIP_CONNECTION_STOP(sc);
      ShipConnectionDelete(sc);
    }
  }

  // The server goes after the connections, which call back into it when they are deleted, and before the mutex that its
  // handshake threads use through the callbacks
  if (sn->http_server != NULL) {
    HttpServerDelete(sn->http_server);
    sn->http_server = NULL;
  }

  EebusMutexDelete(sn->mutex);
  sn->mutex = NULL;

  NodeConnectionContainerDelete(sn->connections);
  sn->connections = NULL;

  EebusQueueDelete(sn->msg_queue);
  sn->msg_queue = NULL;

  SHIP_NODE_DEBUG_PRINTF("ShipNode::%s(): end\n", __func__);
}

void ShipNodeOnMdnsEntriesFoundCallback(Vector* found_entries, void* ctx) {
  ShipNode* const sn = (ShipNode*)ctx;

  if (sn->cancel) {
    return;
  }

  if (found_entries == NULL) {
    return;
  }

  EEBUS_MUTEX_LOCK(sn->mutex);
  VectorFreeElements(sn->mdns_entries);
  VectorMove(sn->mdns_entries, found_entries);
  EEBUS_FREE(found_entries);
  EEBUS_MUTEX_UNLOCK(sn->mutex);

  sn->search_for_remote_ski = true;
  if (sn->ship_node_reader != NULL) {
    SHIP_NODE_READER_ON_REMOTE_SERVICES_UPDATE(sn->ship_node_reader, sn->mdns_entries);
  }

  if (ShipNodeIsClientSupported(sn)) {
    ShipNodeQueueMessage queue_msg = {
        .type            = kShipNodeQueueMsgTypeMdnsEntriesFound,
        .ship_connection = NULL,
        .had_error       = false,
        .ski             = NULL,
    };

    EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
  }
}

bool IsRemoteServiceForSkiPaired(InfoProviderObject* self, const char* ski) {
  ShipNode* const sn = SHIP_NODE(self);
  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  const bool paired        = (nc != NULL) && NODE_CONNECTION(nc)->is_trusted;
  EEBUS_MUTEX_UNLOCK(sn->mutex);
  return paired;
}

static bool ShipNodeAcceptPendingTrust(ShipConnectionObject* sc, uint64_t approval_id, void* ctx) {
  ShipNode* const sn = (ShipNode*)ctx;
  bool accepted      = false;
  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* obj = NODE_CONNECTION_CONTAINER_FIND_WITH_SHIP_CONNECTION(sn->connections, sc);

  NodeConnection* nc = (obj == NULL) ? NULL : NODE_CONNECTION(obj);
  if (!sn->cancel && (nc != NULL)) {
    if (approval_id == 0) {
      // addCu establishes certificate trust independently of this handshake.
      accepted = nc->is_trusted;
    } else if (NodeConnectionHasPendingApproval(nc, sc, approval_id)) {
      nc->pending_approval_id = 0;
      nc->is_trusted          = true;
      nc->provisional         = false;
      accepted                = true;
    }
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  return accepted;
}

static void ShipNodeDiscardPendingTrust(ShipNode* self, ShipConnectionObject* sc, uint64_t approval_id) {
  EEBUS_MUTEX_LOCK(self->mutex);
  NodeConnectionObject* obj = NODE_CONNECTION_CONTAINER_FIND_WITH_SHIP_CONNECTION(self->connections, sc);

  NodeConnection* nc = (obj == NULL) ? NULL : NODE_CONNECTION(obj);
  if (NodeConnectionHasPendingApproval(nc, sc, approval_id)) {
    nc->pending_approval_id = 0;
  }

  EEBUS_MUTEX_UNLOCK(self->mutex);
}

void CloseShipConnection(ShipNode* self, ShipConnectionObject* sc, bool had_error) {
  UNUSED(had_error);

  if (sc == NULL) {
    return;
  }

  // Scan by pointer identity — never dereferences sc, safe even for dangling
  // pointers from a double-close event on a replaced connection.
  EEBUS_MUTEX_LOCK(self->mutex);

  char* ski                = NULL;
  uint32_t retry_delay     = 0;
  bool discard             = false;
  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SHIP_CONNECTION(self->connections, sc);
  if (nc != NULL) {
    discard     = NODE_CONNECTION(nc)->provisional && !NODE_CONNECTION(nc)->is_trusted;
    ski         = StringCopy(NODE_CONNECTION_GET_SKI(nc));
    retry_delay = NODE_CONNECTION_ON_CONNECTION_CLOSED(nc);
    if (discard) {
      NODE_CONNECTION_CONTAINER_REMOVE_WITH_SKI(self->connections, NODE_CONNECTION_GET_SKI(nc));
    } else if (!self->cancel && (retry_delay > 0)) {
      NODE_CONNECTION_SCHEDULE_RETRY(nc, retry_delay);
    }
  }

  EEBUS_MUTEX_UNLOCK(self->mutex);

  if (nc != NULL) {
    SHIP_CONNECTION_STOP(sc);
    SHIP_NODE_DEBUG_PRINTF("%s(), connection closed\n", __func__);
    SHIP_NODE_READER_ON_REMOTE_SKI_DISCONNECTED(self->ship_node_reader, ski);
    ShipConnectionDelete(sc);

    if (!self->cancel && !discard && (retry_delay == 0) && (ski != NULL)) {
      ShipNodeConnectToPendingSki(self, ski);
    }
  }
  StringDelete(ski);
  // else: orphaned/double close — sc must NOT be dereferenced
}

static bool ShipNodeIsCurrentPairingPeer(const ShipNode* self, const NodeConnection* peer) {
  return (peer != NULL) && peer->is_trusted && peer->trusted_by_pairing
         && ShipNodeFingerprintMatches(peer->expected_fingerprint, self->remote_fingerprint);
}

static bool ShipNodeIsPairingMessageExchangeAvailable(void* ctx) {
  ShipNode* const sn = (ShipNode*)ctx;
  bool available     = false;
  EEBUS_MUTEX_LOCK(sn->mutex);
  for (size_t i = 0; (i < NODE_CONNECTION_CONTAINER_GET_SIZE(sn->connections)) && !available; ++i) {
    const NodeConnection* const peer = NODE_CONNECTION(NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(sn->connections, i));
    available = (peer->connection != NULL) && peer->handshake_complete && ShipNodeIsCurrentPairingPeer(sn, peer);
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);
  return available;
}

void HandleConnectionClosed(InfoProviderObject* self, ShipConnectionObject* sc, bool had_error) {
  ShipNode* const sn = SHIP_NODE(self);

  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc    = NODE_CONNECTION_CONTAINER_FIND_WITH_SHIP_CONNECTION(sn->connections, sc);
  bool current_pairing_closed = false;
  if (nc != NULL) {
    current_pairing_closed
        = NODE_CONNECTION(nc)->handshake_complete && ShipNodeIsCurrentPairingPeer(sn, NODE_CONNECTION(nc));
    NODE_CONNECTION(nc)->pending_approval_id = 0;
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  if (sn->cancel) {
    return;
  }

  // Section 4.3.1, item a.i: after the current devZ's established connection
  // closes, wait 15 minutes before processing addCu requests again.
  // NotifyMessageExchange() resets the timer from this last moment of
  // communication availability. Failed handshakes must not reset it.
  if (current_pairing_closed && (sn->ship_pairing != NULL)) {
    SHIP_PAIRING_NOTIFY_MESSAGE_EXCHANGE(sn->ship_pairing);
  }

  ShipNodePostConnectionClose(sn, sc, had_error);
}

void ReportServiceShipId(InfoProviderObject* self, const char* service_id, const char* ship_id) {
  ShipNode* const sn = SHIP_NODE(self);
  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, service_id);
  if ((nc != NULL) && (NODE_CONNECTION(nc)->ship_id == NULL)) {
    NODE_CONNECTION(nc)->ship_id = StringCopy(ship_id);
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);
  SHIP_NODE_READER_ON_SHIP_ID_UPDATE(sn->ship_node_reader, service_id, ship_id);
}

bool IsWaitingForTrustAllowed(InfoProviderObject* self, const char* ski) {
  const ShipNode* const sn = SHIP_NODE(self);
  return SHIP_NODE_READER_IS_WAITING_FOR_TRUST_ALLOWED(sn->ship_node_reader, ski);
}

void HandleShipStateUpdate(InfoProviderObject* self, const char* ski, SmeState state, const char* err) {
  UNUSED(err);
  ShipNode* const sn = SHIP_NODE(self);

  SHIP_NODE_READER_ON_SHIP_STATE_UPDATE(sn->ship_node_reader, ski, state);

  if (state == kDataExchange) {
    bool just_completed            = false;
    bool current_pairing_connected = false;
    ShipPeerIdentity peer          = {0};

    EEBUS_MUTEX_LOCK(sn->mutex);
    NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
    ShipConnectionObject* sc = (nc != NULL) ? NODE_CONNECTION(nc)->connection : NULL;
    // A state update keyed by SKI can arrive from a superseded connection.
    if ((sc != NULL) && (SHIP_CONNECTION_GET_SHIP_STATE(sc, NULL) == kDataExchange)) {
      just_completed            = NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc);
      current_pairing_connected = just_completed && ShipNodeIsCurrentPairingPeer(sn, NODE_CONNECTION(nc));
      if (just_completed) {
        peer.ship_id = StringCopy(NODE_CONNECTION(nc)->ship_id);
        const WebsocketPeerIdentity* identity
            = WebsocketGetStoredPeerIdentity(SHIP_CONNECTION_GET_WEBSOCKET_CONNECTION(sc));
        if (identity != NULL) {
          peer.ski = StringCopy(identity->ski);
          if (current_pairing_connected && ShipNodeFingerprintMatches(identity->fingerprint, sn->remote_fingerprint)) {
            peer.pairing_fingerprint = StringCopy(identity->fingerprint);
          }
        }
      }
    }

    EEBUS_MUTEX_UNLOCK(sn->mutex);
    // Section 4.3.1, item b.ii: a successful connection to the current devZ
    // deactivates addCu again if the reactivation interval already elapsed.
    if (current_pairing_connected && (sn->ship_pairing != NULL)) {
      SHIP_PAIRING_NOTIFY_MESSAGE_EXCHANGE(sn->ship_pairing);
    }

    if (just_completed) {
      SHIP_NODE_READER_ON_REMOTE_SKI_CONNECTED(sn->ship_node_reader, ski);
      SHIP_NODE_READER_ON_PEER_CONNECTED(sn->ship_node_reader, &peer);
      StringDelete((char*)peer.ship_id);
      StringDelete((char*)peer.ski);
      StringDelete((char*)peer.pairing_fingerprint);
    }
  }
}

DataReaderObject* SetupRemoteDevice(InfoProviderObject* self, const char* ski, DataWriterObject* data_writer) {
  const ShipNode* const sn = SHIP_NODE(self);

  return SHIP_NODE_READER_SETUP_REMOTE_DEVICE(sn->ship_node_reader, ski, data_writer);
}

ShipPairingObject* GetShipPairing(ShipNodeObject* self) {
  return SHIP_NODE(self)->ship_pairing;
}

EebusError AnnounceShipPairingRequest(ShipNodeObject* self, const ShipPairingEntry* entry) {
  ShipNode* const sn = SHIP_NODE(self);

  if (sn->mdns == NULL) {
    return kEebusErrorInit;
  }

  if (entry == NULL) {
    SHIP_MDNS_DEREGISTER_PAIRING_SERVICE(sn->mdns);
    return kEebusErrorOk;
  }

  return SHIP_MDNS_REGISTER_PAIRING_SERVICE(sn->mdns, entry);
}

/**
 * @brief Starts or stops looking for shippairing requests
 *
 * A node that has no secret, or that is already paired and so is no longer
 * processing addCu-requests, would reject every request it was given. Rather
 * than discover and resolve announcements in order to throw them away, it stops
 * asking for them, and starts again if that changes.
 */
void ShipNodeOnPairingEnabledCallback(bool enabled, void* ctx) {
  ShipNode* const sn = (ShipNode*)ctx;

  ShipNodeReaderObject* const reader = sn->ship_node_reader;
  if (reader != NULL) {
    SHIP_NODE_READER_ON_SHIP_PAIRING_ENABLED(reader, enabled);
  }

  if (sn->mdns == NULL) {
    return;
  }

  if (enabled) {
    SHIP_MDNS_START_PAIRING_BROWSE(sn->mdns, ShipNodeOnPairingEntriesFoundCallback, sn);
  } else {
    SHIP_MDNS_STOP_PAIRING_BROWSE(sn->mdns);
  }
}

/**
 * @brief Evaluates the shippairing requests a browse turned up
 *
 * Everything discovered arrives here, because only the evaluator can tell which
 * requests are ours and genuine. Section 9 forbids evaluating two at once, and
 * they are taken one at a time from the browsing thread.
 */
void ShipNodeOnPairingEntriesFoundCallback(Vector* found_entries, void* ctx) {
  ShipNode* const sn = (ShipNode*)ctx;

  if ((found_entries == NULL) || (sn == NULL)) {
    return;
  }

  for (size_t i = 0; (i < VectorGetSize(found_entries)) && !sn->cancel; ++i) {
    const ShipPairingEntry* const entry = (const ShipPairingEntry*)VectorGetElement(found_entries, i);
    if ((entry == NULL) || (sn->ship_pairing == NULL)) {
      continue;
    }

    if (SHIP_PAIRING_EVALUATE(sn->ship_pairing, entry) != kShipPairingResultAccepted) {
      continue;
    }

    SHIP_NODE_DEBUG_PRINTF("%s(), accepted a shippairing request from %s\n", __func__, entry->trust_id);

    // Section 10.2: from here the node is recognised by the certificate the
    // request named, since nothing yet knows its SKI.
    RegisterRemoteFingerprint(SHIP_NODE_OBJECT(sn), entry->trust_par);

    const EebusError register_err
        = ShipNodeRegisterPeerTrust(sn, entry->trust_id, entry->trust_par, kPeerTrustFromPairingRequest);
    if (register_err != kEebusErrorOk) {
      SHIP_NODE_DEBUG_PRINTF("%s(), could not configure peer discovery: %d\n", __func__, register_err);
    }

    // Section 10.4: the trust store is the integrator's, so it is told to
    // record the node. Section 10.3 requires any previously paired node to be
    // untrusted at the same time.
    SHIP_NODE_READER_ON_SHIP_PAIRING_ACCEPTED(
        sn->ship_node_reader,
        entry->trust_id,
        entry->trust_par,
        entry->trust_curve
    );
  }

  VectorFreeElements(found_entries);
  VectorDestruct(found_entries);
  EEBUS_FREE(found_entries);
}

static NodeConnectionObject* ShipNodeFindPeerForRegistration(
    ShipNode* sn,
    const char* ship_id,
    const char* fingerprint,
    PeerTrustSource trust_source
) {
  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SHIP_ID(sn->connections, ship_id);
  // If the SHIP ID is not stored yet, reuse a trusted entry with the same expected certificate fingerprint.
  if (nc == NULL) {
    nc = NODE_CONNECTION_CONTAINER_FIND_WITH_FINGERPRINT(sn->connections, fingerprint);
  }

  // An accepted pairing request can identify an untrusted incoming peer by the certificate it presented.
  if ((nc == NULL) && (trust_source == kPeerTrustFromPairingRequest)) {
    for (size_t i = 0; i < NODE_CONNECTION_CONTAINER_GET_SIZE(sn->connections); ++i) {
      NodeConnectionObject* candidate = NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(sn->connections, i);
      // Reuse the connection whose presented certificate matches the fingerprint authorized by the request.
      if (ShipNodeFingerprintMatches(NODE_CONNECTION(candidate)->peer_fingerprint, fingerprint)) {
        nc = candidate;
        break;
      }
    }
  }

  // If stored identities did not locate the peer, use discovery to map the SHIP ID to an existing SKI entry.
  if (nc == NULL) {
    for (size_t i = 0; i < VectorGetSize(sn->mdns_entries); ++i) {
      const MdnsEntry* entry = VectorGetElement(sn->mdns_entries, i);
      // The advertised SHIP ID selects the SKI entry to update; it does not authenticate the peer.
      if ((entry->id != NULL) && (strcmp(entry->id, ship_id) == 0)) {
        nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, entry->ski);
        break;
      }
    }
  }

  return nc;
}

// Caller holds the node mutex. Reports any connection to close after registration.
static EebusError ShipNodeCheckPeerRegistration(
    NodeConnectionObject* nc,
    const char* fingerprint,
    PeerTrustSource trust_source,
    ShipConnectionObject** close_connection
) {
  *close_connection = NULL;
  // An active attempt needs special handling when its expected fingerprint is unset or differs from the new one.
  if ((nc != NULL) && NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc)
      && !ShipNodeFingerprintMatches(NODE_CONNECTION(nc)->expected_fingerprint, fingerprint)) {
    // Direct configuration cannot authenticate an attempt already in progress; the caller must stop it first.
    if (trust_source == kPeerTrustConfigured) {
      return kEebusErrorCommunicationBusy;
    }

    // An accepted request can keep the active connection only if its presented certificate matches the request.
    if (!ShipNodeFingerprintMatches(NODE_CONNECTION(nc)->peer_fingerprint, fingerprint)) {
      *close_connection = NODE_CONNECTION(nc)->connection;
    }
  }

  return kEebusErrorOk;
}

static void ShipNodeSchedulePeerConnection(ShipNode* sn, ShipConnectionObject* close_connection) {
  if (close_connection != NULL) {
    // Close the existing connection and retry with the new required certificate fingerprint.
    ShipNodePostConnectionClose(sn, close_connection, false);
  }

  if (ShipNodeIsClientSupported(sn)) {
    ShipNodeQueueMessage msg = {.type = kShipNodeQueueMsgTypeMdnsEntriesFound};
    EEBUS_QUEUE_SEND(sn->msg_queue, &msg, kTimeoutInfinite);
  }
}

/**
 * @brief Configures peer trust and schedules connection actions
 *
 * The SHIP ID locates the peer and the fingerprint authenticates its certificate.
 * Success does not mean a connection has been established.
 */
EebusError
ShipNodeRegisterPeerTrust(ShipNode* sn, const char* ship_id, const char* fingerprint, PeerTrustSource trust_source) {
  uint8_t hash[32];
  if (StringIsEmpty(ship_id) || (strlen(ship_id) > 63) || !StringHexToBytes(fingerprint, hash, sizeof(hash))) {
    return kEebusErrorInputArgument;
  }

  char* id_copy          = StringCopy(ship_id);
  char* fingerprint_copy = StringCopy(fingerprint);
  if ((id_copy == NULL) || (fingerprint_copy == NULL)) {
    StringDelete(id_copy);
    StringDelete(fingerprint_copy);
    return kEebusErrorMemoryAllocate;
  }

  ShipConnectionObject* close_connection = NULL;
  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc = ShipNodeFindPeerForRegistration(sn, ship_id, fingerprint, trust_source);
  const EebusError ret     = ShipNodeCheckPeerRegistration(nc, fingerprint, trust_source, &close_connection);
  if (ret != kEebusErrorOk) {
    EEBUS_MUTEX_UNLOCK(sn->mutex);
    StringDelete(id_copy);
    StringDelete(fingerprint_copy);
    return ret;
  }

  if (nc == NULL) {
    nc = NODE_CONNECTION_CONTAINER_GET_OR_CREATE(sn->connections, NULL, sn, ShipNodeRetryTimerCallback);
  }

  if (nc == NULL) {
    EEBUS_MUTEX_UNLOCK(sn->mutex);
    StringDelete(id_copy);
    StringDelete(fingerprint_copy);
    return kEebusErrorMemoryAllocate;
  }

  NodeConnection* peer = NODE_CONNECTION(nc);
  StringDelete(peer->ship_id);
  StringDelete(peer->expected_fingerprint);
  peer->ship_id              = id_copy;
  peer->expected_fingerprint = fingerprint_copy;
  peer->is_trusted           = true;
  peer->provisional          = false;
  peer->trusted_by_pairing   = peer->trusted_by_pairing || (trust_source == kPeerTrustFromPairingRequest);
  EEBUS_MUTEX_UNLOCK(sn->mutex);

  ShipNodeSchedulePeerConnection(sn, close_connection);
  return kEebusErrorOk;
}

EebusError RegisterRemoteFingerprintWithShipId(ShipNodeObject* self, const char* ship_id, const char* fingerprint) {
  return ShipNodeRegisterPeerTrust(SHIP_NODE(self), ship_id, fingerprint, kPeerTrustConfigured);
}

EebusError RestoreShipPairingPeer(ShipNodeObject* self, const char* ship_id, const char* fingerprint) {
  ShipNode* const sn = SHIP_NODE(self);
  if (sn->ship_pairing == NULL) {
    return kEebusErrorInputArgument;
  }

  const EebusError err = ShipNodeRegisterPeerTrust(sn, ship_id, fingerprint, kPeerTrustFromPairingRequest);
  if (err != kEebusErrorOk) {
    return err;
  }

  RegisterRemoteFingerprint(self, fingerprint);
  return kEebusErrorOk;
}

void RegisterRemoteFingerprint(ShipNodeObject* self, const char* fingerprint) {
  ShipNode* const sn = SHIP_NODE(self);

  EEBUS_MUTEX_LOCK(sn->mutex);
  const bool replacing
      = !StringIsEmpty(sn->remote_fingerprint) && !ShipNodeFingerprintMatches(sn->remote_fingerprint, fingerprint);

  ShipNodeQueueMessage revoke_msg = {
      .type        = kShipNodeQueueMsgTypeRevokePairingFingerprint,
      .fingerprint = replacing ? StringCopy(sn->remote_fingerprint) : NULL,
  };

  if (replacing) {
    for (size_t i = 0; i < NODE_CONNECTION_CONTAINER_GET_SIZE(sn->connections); ++i) {
      NodeConnection* nc = NODE_CONNECTION(NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(sn->connections, i));
      if (nc->trusted_by_pairing && ShipNodeFingerprintMatches(nc->expected_fingerprint, sn->remote_fingerprint)) {
        nc->is_trusted          = false;
        nc->provisional         = true;
        nc->pending_approval_id = 0;
      }
    }
  }

  StringDelete(sn->remote_fingerprint);
  sn->remote_fingerprint = StringCopy(fingerprint);
  EEBUS_MUTEX_UNLOCK(sn->mutex);

  if (revoke_msg.fingerprint != NULL) {
    EEBUS_QUEUE_SEND(sn->msg_queue, &revoke_msg, kTimeoutInfinite);
  }

  ShipNodeQueueMessage queue_msg = {.type = kShipNodeQueueMsgTypePromoteFingerprint};
  EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
}

// The SHIP Pairing Service permits one current devZ. Keep classic SKI trust and
// other active connections while withdrawing the previous pairing-derived one.
void ShipNodeRevokePairingFingerprint(ShipNode* sn, const char* fingerprint) {
  Vector to_remove;

  VectorConstruct(&to_remove);
  EEBUS_MUTEX_LOCK(sn->mutex);
  for (size_t i = 0; i < NODE_CONNECTION_CONTAINER_GET_SIZE(sn->connections);) {
    NodeConnectionObject* nc               = NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(sn->connections, i);
    const NodeConnection* const connection = NODE_CONNECTION(nc);
    if (!connection->trusted_by_pairing || !ShipNodeFingerprintMatches(connection->expected_fingerprint, fingerprint)) {
      i += 1;
      continue;
    }
    ShipConnectionObject* sc = NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc);
    // Pairing can trust a peer before its SKI is known, so remove the entry directly.
    NODE_CONNECTION_CONTAINER_REMOVE(sn->connections, nc);
    if (sc != NULL) {
      VectorPushBack(&to_remove, sc);
    }
  }
  EEBUS_MUTEX_UNLOCK(sn->mutex);

  for (size_t i = 0; i < VectorGetSize(&to_remove); ++i) {
    ShipConnectionObject* sc = VectorGetElement(&to_remove, i);
    SHIP_CONNECTION_STOP(sc);
    SHIP_NODE_READER_ON_REMOTE_SKI_DISCONNECTED(sn->ship_node_reader, SHIP_CONNECTION_GET_REMOTE_SKI(sc));
    ShipConnectionDelete(sc);
  }
  VectorDestruct(&to_remove);
}

EebusError UnregisterRemoteFingerprintWithShipId(ShipNodeObject* self, const char* ship_id, const char* fingerprint) {
  ShipNode* const sn = SHIP_NODE(self);

  uint8_t hash[32];
  if (StringIsEmpty(ship_id) || (strlen(ship_id) > 63) || !StringHexToBytes(fingerprint, hash, sizeof(hash))) {
    return kEebusErrorInputArgument;
  }

  ShipNodeQueueMessage queue_msg = {
      .type        = kShipNodeQueueMsgTypeUnregisterFingerprint,
      .ship_id     = StringCopy(ship_id),
      .fingerprint = StringCopy(fingerprint),
  };

  if ((queue_msg.ship_id == NULL) || (queue_msg.fingerprint == NULL)) {
    ShipNodeQueueMsgDeallocator(&queue_msg);
    return kEebusErrorMemoryAllocate;
  }

  EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
  return kEebusErrorOk;
}

// Runs on the connection loop thread, which owns connection teardown. Removes
// every matching entry, so that none is left behind if there are several.
void ShipNodeUnregisterFingerprint(ShipNode* sn, const char* ship_id, const char* fingerprint) {
  Vector to_remove;

  VectorConstruct(&to_remove);
  EEBUS_MUTEX_LOCK(sn->mutex);
  for (size_t i = 0; i < NODE_CONNECTION_CONTAINER_GET_SIZE(sn->connections);) {
    NodeConnectionObject* nc         = NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(sn->connections, i);
    const NodeConnection* const peer = NODE_CONNECTION(nc);
    if (!ShipNodePeerMatches(
            peer->trusted_by_pairing,
            peer->ship_id,
            peer->expected_fingerprint,
            ship_id,
            fingerprint
        )) {
      i += 1;
      continue;
    }
    ShipConnectionObject* sc = NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc);
    NODE_CONNECTION_CONTAINER_REMOVE(sn->connections, nc);
    if (sc != NULL) {
      VectorPushBack(&to_remove, sc);
    }
  }
  EEBUS_MUTEX_UNLOCK(sn->mutex);

  for (size_t i = 0; i < VectorGetSize(&to_remove); ++i) {
    ShipConnectionObject* sc = VectorGetElement(&to_remove, i);
    SHIP_CONNECTION_STOP(sc);
    SHIP_NODE_READER_ON_REMOTE_SKI_DISCONNECTED(sn->ship_node_reader, SHIP_CONNECTION_GET_REMOTE_SKI(sc));
    ShipConnectionDelete(sc);
  }
  VectorDestruct(&to_remove);
}

// Runs on the connection loop thread, which owns connection teardown. Each
// pending peer retains the certificate it presented, so only the peer named by
// the accepted request is promoted when several connections are active.
void ShipNodePromoteFingerprint(ShipNode* sn) {
  EEBUS_MUTEX_LOCK(sn->mutex);
  const size_t connection_count = NODE_CONNECTION_CONTAINER_GET_SIZE(sn->connections);
  EEBUS_MUTEX_UNLOCK(sn->mutex);
  for (size_t i = 0; i < connection_count; ++i) {
    EEBUS_MUTEX_LOCK(sn->mutex);
    NodeConnectionObject* nc         = NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(sn->connections, i);
    NodeConnection* const connection = NODE_CONNECTION(nc);
    ShipConnectionObject* sc         = connection->connection;
    bool promote = ShipNodeShouldPromotePendingPeer(sc != NULL, connection->peer_fingerprint, sn->remote_fingerprint);
    if (promote) {
      char* const expected_fingerprint = StringCopy(sn->remote_fingerprint);
      promote                          = (expected_fingerprint != NULL);
      if (promote) {
        connection->is_trusted         = true;
        connection->provisional        = false;
        connection->trusted_by_pairing = true;
        StringDelete(connection->expected_fingerprint);
        connection->expected_fingerprint = expected_fingerprint;
      }
    }
    EEBUS_MUTEX_UNLOCK(sn->mutex);

    if (promote && (SHIP_CONNECTION_GET_SHIP_STATE(sc, NULL) == kSmeHelloStatePendingListen)) {
      ShipConnectionApprovePendingHandshakeWithToken(sc, 0, ShipNodeAcceptPendingTrust, sn);
    }
  }
}

bool SkiMatches(const char* ski_a, const char* ski_b) {
  if (StringIsEmpty(ski_a) || StringIsEmpty(ski_b)) {
    return false;
  }

  return StringEqualsIgnoreCase(ski_a, ski_b);
}

static bool ShipNodeFindServiceForPeer(ShipNode* self, NodeConnectionObject* nc, MdnsEntry* found_entry) {
  if (self->cancel) {
    return false;
  }

  const size_t size = VectorGetSize(self->mdns_entries);
  if (size == 0) {
    return false;
  }

  for (size_t i = 0; i < size; i++) {
    MdnsEntry* entry    = (MdnsEntry*)VectorGetElement(self->mdns_entries, i);
    const char* ship_id = NODE_CONNECTION(nc)->ship_id;
    const bool matches  = !StringIsEmpty(ship_id) && !StringIsEmpty(NODE_CONNECTION(nc)->expected_fingerprint)
                              ? ((entry->id != NULL) && (strcmp(entry->id, ship_id) == 0))
                              : SkiMatches(entry->ski, NODE_CONNECTION_GET_SKI(nc));
    if (matches && !StringIsEmpty(entry->ski)) {
      *found_entry = *entry;
      return true;
    }
  }

  return false;
}

// Attempt a client connection for nc.  Must be called with mutex held;
// nc must be non-NULL with no attempt already running.
static void ShipNodeConnectToPendingSkiInternal(ShipNode* self, NodeConnectionObject* nc) {
  if (NodeConnectionIsPairingCancelled(nc)) {
    return;
  }

  const char* ski = NODE_CONNECTION_GET_SKI(nc);
  if (NODE_CONNECTION_IS_INBOUND_HANDSHAKE(nc)) {
    SHIP_NODE_DEBUG_PRINTF("%s(), not dialling %.8s, its inbound handshake is running\n", __func__, ski);
    return;
  }

  MdnsEntry found = {0};
  if (!ShipNodeFindServiceForPeer(self, nc, &found)) {
    return;
  }

  NodeConnection* peer = NODE_CONNECTION(nc);
  if (!SkiMatches(ski, found.ski)) {
    // Discovery locates the endpoint. Its SKI is checked against the certificate
    // for bookkeeping; trust still depends on the configured fingerprint.
    NodeConnectionObject* existing = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(self->connections, found.ski);
    if ((existing != NULL) && (existing != nc)) {
      return;
    }

    char* ski_copy = StringCopy(found.ski);
    if (ski_copy == NULL) {
      return;
    }

    StringDelete((char*)peer->ski);
    peer->ski = ski_copy;
    ski       = ski_copy;
  }

  const char* const uri = MdnsEntryToUri(&found);
  SHIP_NODE_DEBUG_PRINTF("[SHIP] client connecting to %s\n", uri);

  WebsocketCreatorObject* wsc
      = WebsocketClientCreatorCreateWithFingerprint(uri, self->tsl_certificate, ski, peer->expected_fingerprint);

  StringDelete((char*)uri);

  NODE_CONNECTION_CLIENT_CONNECT(nc, wsc, self->local_service_details->ship_id);
  WebsocketCreatorDelete(wsc);
}

static void ShipNodeConnectToPendingSki(ShipNode* self, const char* ski) {
  if (!ShipNodeIsClientSupported(self)) {
    return;
  }

  EEBUS_MUTEX_LOCK(self->mutex);
  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(self->connections, ski);
  if ((nc != NULL) && !NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc)) {
    ShipNodeConnectToPendingSkiInternal(self, nc);
  }

  EEBUS_MUTEX_UNLOCK(self->mutex);
}

static void ShipNodeConnectToAllPendingSkis(ShipNode* self) {
  if (!ShipNodeIsClientSupported(self)) {
    return;
  }

  EEBUS_MUTEX_LOCK(self->mutex);

  for (size_t i = 0; i < NODE_CONNECTION_CONTAINER_GET_SIZE(self->connections); ++i) {
    NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(self->connections, i);
    if (!NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc)) {
      ShipNodeConnectToPendingSkiInternal(self, nc);
    }
  }

  self->search_for_remote_ski = false;
  EEBUS_MUTEX_UNLOCK(self->mutex);
}

static void ShipNodeApprovePendingHandshake(ShipNode* self, ShipConnectionObject* sc, uint64_t approval_id) {
  EEBUS_MUTEX_LOCK(self->mutex);
  NodeConnectionObject* obj = NODE_CONNECTION_CONTAINER_FIND_WITH_SHIP_CONNECTION(self->connections, sc);
  NodeConnection* nc        = (obj == NULL) ? NULL : NODE_CONNECTION(obj);
  const bool current        = NodeConnectionHasPendingApproval(nc, sc, approval_id);
  EEBUS_MUTEX_UNLOCK(self->mutex);

  if (current) {
    if ((SHIP_CONNECTION_GET_SHIP_STATE(sc, NULL) != kSmeHelloStatePendingListen)
        || (ShipConnectionApprovePendingHandshakeWithToken(sc, approval_id, ShipNodeAcceptPendingTrust, self)
            != kEebusErrorOk)) {
      ShipNodeDiscardPendingTrust(self, sc, approval_id);
    }
  }
}

void* ShipNodeConnectionLoop(void* ctx) {
  ShipNode* const sn             = (ShipNode*)ctx;
  ShipNodeQueueMessage queue_msg = {0};
  EebusError err                 = kEebusErrorOk;

  while (!sn->cancel) {
    err = EEBUS_QUEUE_RECEIVE(sn->msg_queue, &queue_msg, kTimeoutInfinite);
    if (err != kEebusErrorOk) {
      continue;
    }

    if (queue_msg.type == kShipNodeQueueMsgTypeMdnsEntriesFound) {
      ShipNodeConnectToAllPendingSkis(sn);
    } else if (queue_msg.type == kShipNodeQueueMsgTypeShipConnectionClosed) {
      CloseShipConnection(sn, queue_msg.ship_connection, queue_msg.had_error);
    } else if (queue_msg.type == kShipNodeQueueMsgTypeShipUnregisterSki) {
      ShipNodeUnregisterSki(SHIP_NODE_OBJECT(sn), queue_msg.ski);
    } else if (queue_msg.type == kShipNodeQueueMsgTypeShipRegisterSki) {
      ShipNodeRegisterSki(SHIP_NODE_OBJECT(sn), queue_msg.ski, queue_msg.is_trusted);
      ShipNodeConnectToPendingSki(sn, queue_msg.ski);
    } else if (queue_msg.type == kShipNodeQueueMsgTypeShipCancelPairingSki) {
      ShipNodeCancelPairingSki(SHIP_NODE_OBJECT(sn), queue_msg.ski);
    } else if (queue_msg.type == kShipNodeQueueMsgTypeRetryConnectionForSki) {
      ShipNodeConnectToPendingSki(sn, queue_msg.ski);
    } else if (queue_msg.type == kShipNodeQueueMsgTypePromoteFingerprint) {
      ShipNodePromoteFingerprint(sn);
    } else if (queue_msg.type == kShipNodeQueueMsgTypeApprovePendingSki) {
      ShipNodeApprovePendingHandshake(sn, queue_msg.ship_connection, queue_msg.approval_id);
    } else if (queue_msg.type == kShipNodeQueueMsgTypeRevokePairingFingerprint) {
      ShipNodeRevokePairingFingerprint(sn, queue_msg.fingerprint);
    } else if (queue_msg.type == kShipNodeQueueMsgTypeUnregisterFingerprint) {
      ShipNodeUnregisterFingerprint(sn, queue_msg.ship_id, queue_msg.fingerprint);
    }

    ShipNodeQueueMsgDeallocator(&queue_msg);
  }

  return NULL;
}

// Stops and deletes a connection that was replaced by a newer one, and, if the
// application had been told it connected, tells it it disconnected - before the
// replacing connection exists, so the application can not see the new
// connection's setup followed by the old one's removal. Must be called without
// the node mutex (stopping joins the connection's thread).
static void ShipNodeRetireConnection(ShipNode* self, ShipConnectionObject* sc, bool was_established) {
  if (sc == NULL) {
    return;
  }

  SHIP_CONNECTION_STOP(sc);
  if (was_established) {
    SHIP_NODE_READER_ON_REMOTE_SKI_DISCONNECTED(self->ship_node_reader, SHIP_CONNECTION_GET_REMOTE_SKI(sc));
  }

  ShipConnectionDelete(sc);
}

// Second half of replacing a running connection by an inbound one: retire the old
// one, then create the new one. Returns 0 if the inbound connection was accepted.
static int ShipNodeReplaceConnection(
    ShipNode* sn,
    const char* ski,
    WebsocketCreatorObject* websocket_creator,
    ShipConnectionObject* old_sc,
    bool old_was_established
) {
  ShipNodeRetireConnection(sn, old_sc, old_was_established);

  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* const nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  bool is_connect_started        = false;
  if ((nc != NULL) && !sn->cancel) {
    if (NODE_CONNECTION_SERVER_CONNECT(nc, websocket_creator, sn->local_service_details->ship_id) == kEebusErrorOk) {
      is_connect_started = true;
    }
  }

  if (!is_connect_started && (nc != NULL)) {
    NODE_CONNECTION_CLEAR_ATTEMPT(nc);
  }
  EEBUS_MUTEX_UNLOCK(sn->mutex);

  if (!is_connect_started) {
    SHIP_NODE_DEBUG_PRINTF("%s(), replacing the connection failed\n", __func__);
    return -1;
  }

  return 0;
}

// Result of ShipNodeDecideIncomingConnection(): the inbound connection was accepted, but a running connection must be
// torn down first
enum { kShipNodeIncomingReplace = 1 };

// Simultaneous open: an inbound connection arrives from a SKI to which our own outbound (client) connection is still
// in flight. SHIP 12.2.2: the node with the bigger SKI takes the server role and replaces its client, the smaller one
// refuses the inbound connection, but only once (NODE_CONNECTION_SHOULD_YIELD()). Must be called with the mutex held.
// Returns kShipNodeIncomingReplace if the inbound connection was accepted: *replaced is then the client connection,
// which the caller stops before it creates the server connection, so that the callbacks of the old one cannot reach
// the new one (they identify the peer by its SKI only). Returns -1 if it was refused.
int ShipNodeDecideSimopen(ShipNode* sn, NodeConnectionObject* nc, const char* ski, ShipConnectionObject** replaced) {
  const char* const local_ski = ServiceDetailsGetSki(sn->local_service_details);
  SHIP_NODE_DEBUG_PRINTF("[SHIP-SIMOPEN] %s(), local ski=%.8s, remote ski=%.8s\n", __func__, local_ski, ski);

  const int cmp = StringCompareIgnoreCase(local_ski, ski);
  if (cmp == 0) {
    return -1;  // our own SKI: never a real peer
  }

  if ((cmp < 0) && NODE_CONNECTION_SHOULD_YIELD(nc)) {
    // Local SKI is lower: yield, the remote side accepts our outgoing client connection
    SHIP_NODE_DEBUG_PRINTF("[SHIP-SIMOPEN] %s(), yield to remote (local SKI < remote SKI)\n", __func__);
    return -1;
  }

  SHIP_NODE_DEBUG_PRINTF(
      "[SHIP-SIMOPEN] %s(), take server role (%s)\n",
      __func__,
      (cmp > 0) ? "local SKI > remote SKI" : "the peer keeps dialing in, our outbound attempt is not completing"
  );

  // An outbound connection in flight has not completed its handshake, so the application was not told about it
  bool was_established = false;
  *replaced            = NODE_CONNECTION_DETACH_CONNECTION(nc, &was_established);
  return kShipNodeIncomingReplace;
}

// Decides about an inbound connection from the SKI of nc. Must be called with the mutex held.
// Returns 0 if it was accepted, -1 if it was refused, kShipNodeIncomingReplace if it was accepted and the running
// connection has to be replaced: *replaced is then that connection (*replaced_established tells if its handshake was
// complete) and the caller retires it after unlocking.
int ShipNodeDecideIncomingConnection(
    ShipNode* sn,
    NodeConnectionObject* nc,
    const char* ski,
    WebsocketCreatorObject* websocket_creator,
    ShipConnectionObject** replaced,
    bool* replaced_established
) {
  if (NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc)) {
    *replaced_established = false;
    return ShipNodeDecideSimopen(sn, nc, ski, replaced);
  }

  // Both nodes dialed at about the same time and our connection is already established. SHIP 12.2.2 keeps the client
  // connection of the smaller-SKI node, so if we are the smaller one, refuse the inbound connection as while ours is
  // still in flight, but only once, for a peer that has really lost its connection
  const char* const local_ski = ServiceDetailsGetSki(sn->local_service_details);
  if (NODE_CONNECTION_IS_OUTBOUND_ESTABLISHED(nc) && (StringCompareIgnoreCase(local_ski, ski) < 0)
      && NODE_CONNECTION_SHOULD_YIELD(nc)) {
    SHIP_NODE_DEBUG_PRINTF("[SHIP-SIMOPEN] %s(), yield to the established outbound connection\n", __func__);
    return -1;
  }

  if (NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc)) {
    // The same (TLS verified) peer opens a new connection while one to this SKI is running or established: it has lost
    // the old one (a cable pull or a reboot leaves a dead connection nobody closed), so the newest wins (SHIP 12.2.2).
    // Stopping the old one blocks and notifies the application, both outside the lock, so it is only detached here and
    // the caller replaces it. The attempt stays marked as running until then, so nothing else can start.
    SHIP_NODE_DEBUG_PRINTF("[SHIP] %s(), a new connection replaces the running one\n", __func__);
    *replaced = NODE_CONNECTION_DETACH_CONNECTION(nc, replaced_established);
    return kShipNodeIncomingReplace;
  }

  SHIP_NODE_DEBUG_PRINTF("[SHIP] server accept from %.8s... (no simultaneous open)\n", ski);
  if (NODE_CONNECTION_SERVER_CONNECT(nc, websocket_creator, sn->local_service_details->ship_id) != kEebusErrorOk) {
    SHIP_NODE_DEBUG_PRINTF("%s(), creating ship connection failed\n", __func__);
    return -1;
  }

  return 0;
}

int ShipNodeOnWebsocketServerConnectionCallback(const char* ski, WebsocketCreatorObject* websocket_creator, void* ctx) {
  ShipNode* const sn = (ShipNode*)ctx;

  if (sn->cancel) {
    return -1;
  }

  // SKI check and connection decision share one lock — no state-change window between them.
  // Release before EEBUS_QUEUE_SEND (deadlock risk: websocket thread blocks on full queue
  // while the connection loop thread waits for the mutex to drain it).
  EEBUS_MUTEX_LOCK(sn->mutex);

  char fingerprint_buf[HTTP_SERVER_PEER_FINGERPRINT_SIZE];
  const char* const peer_fingerprint = ShipNodeGetPeerFingerprint(sn, ski, fingerprint_buf, sizeof(fingerprint_buf));

  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  if (nc == NULL) {
    nc = NODE_CONNECTION_CONTAINER_FIND_WITH_FINGERPRINT(sn->connections, peer_fingerprint);
  }

  if ((nc != NULL) && NodeConnectionIsPairingCancelled(nc)) {
    EEBUS_MUTEX_UNLOCK(sn->mutex);
    return -1;
  }

  // The stored certificate fingerprint must match even when the SKI is already recognised.
  if ((nc != NULL) && !StringIsEmpty(NODE_CONNECTION(nc)->expected_fingerprint)
      && !ShipNodeFingerprintMatches(peer_fingerprint, NODE_CONNECTION(nc)->expected_fingerprint)) {
    EEBUS_MUTEX_UNLOCK(sn->mutex);
    return -1;
  }

  const bool was_trusted        = (nc != NULL) && NODE_CONNECTION(nc)->is_trusted;
  const char* const trusted_ski = was_trusted ? NODE_CONNECTION_GET_SKI(nc) : NULL;

  const bool recognised_by_current_pairing = ShipNodeFingerprintMatches(peer_fingerprint, sn->remote_fingerprint);

  const bool recognised_by_certificate
      = recognised_by_current_pairing
        || (was_trusted && ShipNodeFingerprintMatches(peer_fingerprint, NODE_CONNECTION(nc)->expected_fingerprint));

  const bool recognised = SkiMatches(ski, trusted_ski) || recognised_by_certificate;
  if (ShipNodeIsUnknownPeerRefused(sn, nc, recognised, ski)) {
    EEBUS_MUTEX_UNLOCK(sn->mutex);
    SHIP_NODE_DEBUG_PRINTF("%s(), Remote SKI and certificate are not trusted\n", __func__);
    return -1;
  }

  if (nc == NULL) {
    nc = NODE_CONNECTION_CONTAINER_GET_OR_CREATE(sn->connections, ski, sn, ShipNodeRetryTimerCallback);
    if (nc != NULL) {
      NODE_CONNECTION(nc)->is_trusted  = recognised || (sn->trust_mode != kEebusTrustModePostTrust);
      NODE_CONNECTION(nc)->provisional = !NODE_CONNECTION(nc)->is_trusted;
    }
  } else if (recognised) {
    NODE_CONNECTION(nc)->is_trusted  = true;
    NODE_CONNECTION(nc)->provisional = false;
  }

  if (nc == NULL) {
    EEBUS_MUTEX_UNLOCK(sn->mutex);
    return -1;
  }

  if (recognised_by_current_pairing) {
    char* const expected_fingerprint = StringCopy(sn->remote_fingerprint);
    if (expected_fingerprint == NULL) {
      NODE_CONNECTION(nc)->is_trusted  = false;
      NODE_CONNECTION(nc)->provisional = true;
      EEBUS_MUTEX_UNLOCK(sn->mutex);
      return -1;
    }

    StringDelete(NODE_CONNECTION(nc)->expected_fingerprint);
    NODE_CONNECTION(nc)->expected_fingerprint = expected_fingerprint;
    NODE_CONNECTION(nc)->trusted_by_pairing   = true;
  }

  if (!SkiMatches(NODE_CONNECTION(nc)->ski, ski)) {
    char* ski_copy = StringCopy(ski);
    if (ski_copy == NULL) {
      EEBUS_MUTEX_UNLOCK(sn->mutex);
      return -1;
    }

    StringDelete((char*)NODE_CONNECTION(nc)->ski);
    NODE_CONNECTION(nc)->ski = ski_copy;
  }

  StringDelete(NODE_CONNECTION(nc)->peer_fingerprint);
  NODE_CONNECTION(nc)->peer_fingerprint = StringCopy(peer_fingerprint);

  ShipConnectionObject* replaced = NULL;
  bool replaced_established      = false;
  const int err = ShipNodeDecideIncomingConnection(sn, nc, ski, websocket_creator, &replaced, &replaced_established);

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  if (err == kShipNodeIncomingReplace) {
    return ShipNodeReplaceConnection(sn, ski, websocket_creator, replaced, replaced_established);
  }

  return err;
}

bool ShipNodeIsClientSupported(ShipNode* self) {
  return (self->role == kShipRoleClient) || (self->role == kShipRoleAuto);
}

bool ShipNodeIsServerSupported(ShipNode* self) {
  return (self->role == kShipRoleServer) || (self->role == kShipRoleAuto);
}

void Start(ShipNodeObject* self) {
  ShipNode* const sn = SHIP_NODE(self);

  if (ShipNodeIsServerSupported(sn)) {
    HTTP_SERVER_START(sn->http_server);
  }

  // Looking for shippairing requests only while one could be accepted. The
  // evaluator reports when that changes, but the secret may have been set
  // before the node was started, so the current answer is applied here too.
  if ((sn->ship_pairing != NULL) && SHIP_PAIRING_IS_ENABLED(sn->ship_pairing)) {
    SHIP_MDNS_START_PAIRING_BROWSE(sn->mdns, ShipNodeOnPairingEntriesFoundCallback, sn);
  }

  SHIP_MDNS_START(sn->mdns);

  sn->connection_thread = EebusThreadCreate(ShipNodeConnectionLoop, sn, EEBUS_SHIP_NODE_STACK_SIZE, "ShipNode");
  if (sn->connection_thread == NULL) {
    SHIP_NODE_DEBUG_PRINTF("%s(), client connection thread creation failed\n", __func__);
  }
}

void Stop(ShipNodeObject* self) {
  ShipNode* const sn = SHIP_NODE(self);

  SHIP_NODE_DEBUG_PRINTF("ShipNode::%s(): begin\n", __func__);
  sn->cancel = true;

  if (sn->connection_thread != NULL) {
    ShipNodeQueueMessage queue_msg = {.type = kShipNodeQueueMsgTypeCancel, .ski = NULL};
    EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
    EEBUS_THREAD_JOIN(sn->connection_thread);
    EebusThreadDelete(sn->connection_thread);
    sn->connection_thread = NULL;
  }

  // Stop all active connections so Destruct never encounters a live connection.
  // Iterate with mutex held but release before SHIP_CONNECTION_STOP (blocks on
  // thread join) to avoid a deadlock with the connection's own close callback.
  for (size_t i = 0; i < NODE_CONNECTION_CONTAINER_GET_SIZE(sn->connections); ++i) {
    EEBUS_MUTEX_LOCK(sn->mutex);
    NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_GET_WITH_INDEX(sn->connections, i);
    ShipConnectionObject* sc = NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc);
    NODE_CONNECTION_STOP_RETRY_TIMER(nc);
    EEBUS_MUTEX_UNLOCK(sn->mutex);

    if (sc != NULL) {
      SHIP_CONNECTION_STOP(sc);
      SHIP_NODE_READER_ON_REMOTE_SKI_DISCONNECTED(sn->ship_node_reader, SHIP_CONNECTION_GET_REMOTE_SKI(sc));
      ShipConnectionDelete(sc);
    }
  }

  SHIP_MDNS_STOP(sn->mdns);

  if (ShipNodeIsServerSupported(sn)) {
    HTTP_SERVER_STOP(sn->http_server);
  }

  SHIP_NODE_DEBUG_PRINTF("ShipNode::%s(): end\n", __func__);
}

void ShipNodeRegisterSki(ShipNodeObject* self, const char* ski, bool is_trusted) {
  ShipNode* const sn = SHIP_NODE(self);

  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc
      = NODE_CONNECTION_CONTAINER_GET_OR_CREATE(sn->connections, ski, sn, ShipNodeRetryTimerCallback);
  if (nc != NULL) {
    NODE_CONNECTION(nc)->is_trusted  = is_trusted;
    NODE_CONNECTION(nc)->provisional = false;

    NODE_CONNECTION(nc)->pending_approval_id = 0;
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);
}

void RegisterRemoteSki(ShipNodeObject* self, const char* ski, bool is_trusted) {
  ShipNode* const sn = SHIP_NODE(self);

  if (!is_trusted) {
    EEBUS_MUTEX_LOCK(sn->mutex);
    NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
    if (nc != NULL) {
      NODE_CONNECTION(nc)->pending_approval_id = 0;
    }

    EEBUS_MUTEX_UNLOCK(sn->mutex);
  }

  ShipNodeQueueMessage queue_msg = {
      .type            = kShipNodeQueueMsgTypeShipRegisterSki,
      .ship_connection = NULL,
      .had_error       = false,
      .is_trusted      = is_trusted,
      .ski             = StringCopy(ski),
  };

  EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
}

void ShipNodeUnregisterSki(ShipNodeObject* self, const char* ski) {
  ShipNode* const sn = SHIP_NODE(self);

  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc         = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  ShipConnectionObject* sc         = NULL;
  ShipConnectionObject* superseded = NULL;

  const bool current_pairing = (nc != NULL) && ShipNodeIsCurrentPairingPeer(sn, NODE_CONNECTION(nc));
  if (current_pairing) {
    StringDelete(sn->remote_fingerprint);
    sn->remote_fingerprint = NULL;
  }

  if (nc != NULL) {
    sc = NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc);
    NODE_CONNECTION_CONTAINER_REMOVE_WITH_SKI(sn->connections, ski);
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  if (superseded != NULL) {
    SHIP_CONNECTION_STOP(superseded);
    ShipConnectionDelete(superseded);
  }

  if (current_pairing && (sn->ship_pairing != NULL)) {
    SHIP_PAIRING_ACTIVATE_ADD_CU(sn->ship_pairing);
  }

  if (sc != NULL) {
    SHIP_CONNECTION_STOP(sc);
    SHIP_NODE_READER_ON_REMOTE_SKI_DISCONNECTED(sn->ship_node_reader, SHIP_CONNECTION_GET_REMOTE_SKI(sc));
    ShipConnectionDelete(sc);
  }
}

void UnregisterRemoteSki(ShipNodeObject* self, const char* ski) {
  ShipNode* const sn = SHIP_NODE(self);

  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  const bool registered    = nc != NULL;
  if (nc != NULL) {
    NODE_CONNECTION(nc)->pending_approval_id = 0;
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  if (!registered) {
    SHIP_NODE_DEBUG_PRINTF("%s(), SKI not registered\n", __func__);
    return;
  }

  ShipNodeQueueMessage queue_msg = {
      .type            = kShipNodeQueueMsgTypeShipUnregisterSki,
      .ship_connection = NULL,
      .had_error       = false,
      .ski             = StringCopy(ski),
  };

  EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
}

void ShipNodeCancelPairingSki(ShipNodeObject* self, const char* ski) {
  ShipNode* const sn = SHIP_NODE(self);

  if (StringIsEmpty(ski)) {
    return;
  }

  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  ShipConnectionObject* sc = NULL;
  if ((nc != NULL) && NODE_CONNECTION(nc)->provisional && !NodeConnectionIsPairingCancelled(nc)) {
    sc = NodeConnectionCancelPairing(nc);
    if (sc == NULL) {
      NODE_CONNECTION_CONTAINER_REMOVE_WITH_SKI(sn->connections, ski);
    }
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  if (sc != NULL) {
    SHIP_CONNECTION_ABORT_PENDING_HANDSHAKE(sc);
  }
}

void ApprovePendingHandshakeWithSki(ShipNodeObject* self, const char* ski) {
  ShipNode* const sn             = SHIP_NODE(self);
  ShipNodeQueueMessage queue_msg = {.type = kShipNodeQueueMsgTypeApprovePendingSki};
  if (StringIsEmpty(ski)) {
    return;
  }

  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* obj = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  NodeConnection* nc        = (obj == NULL) ? NULL : NODE_CONNECTION(obj);
  if (!sn->cancel && (nc != NULL) && !nc->pairing_cancelled && (nc->connection != NULL)
      && (nc->pending_approval_id == 0) && (sn->next_approval_id != UINT64_MAX)) {
    queue_msg.ship_connection = nc->connection;
    queue_msg.approval_id = nc->pending_approval_id = ++sn->next_approval_id;
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  if (queue_msg.ship_connection == NULL) {
    return;
  }

  if (EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite) != kEebusErrorOk) {
    ShipNodeDiscardPendingTrust(sn, queue_msg.ship_connection, queue_msg.approval_id);
  }
}

uint32_t GetPendingWaitingMsWithSki(ShipNodeObject* self, const char* ski) {
  ShipNode* const sn = SHIP_NODE(self);
  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc  = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  ShipConnectionObject* sc  = (nc == NULL) ? NULL : NODE_CONNECTION(nc)->connection;
  const uint32_t waiting_ms = (sc == NULL) ? 0 : SHIP_CONNECTION_GET_PENDING_WAITING_MS(sc);
  EEBUS_MUTEX_UNLOCK(sn->mutex);
  return waiting_ms;
}

void CancelPairingWithSki(ShipNodeObject* self, const char* ski) {
  ShipNode* const sn = SHIP_NODE(self);

  if (StringIsEmpty(ski)) {
    return;
  }

  EEBUS_MUTEX_LOCK(sn->mutex);
  NodeConnectionObject* nc = NODE_CONNECTION_CONTAINER_FIND_WITH_SKI(sn->connections, ski);
  if (nc != NULL) {
    NODE_CONNECTION(nc)->pending_approval_id = 0;
  }

  EEBUS_MUTEX_UNLOCK(sn->mutex);

  ShipNodeQueueMessage queue_msg = {
      .type            = kShipNodeQueueMsgTypeShipCancelPairingSki,
      .ship_connection = NULL,
      .had_error       = false,
      .ski             = StringCopy(ski),
  };

  EEBUS_QUEUE_SEND(sn->msg_queue, &queue_msg, kTimeoutInfinite);
}
