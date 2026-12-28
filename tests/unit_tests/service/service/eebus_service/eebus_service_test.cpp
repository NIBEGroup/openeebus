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
#include "src/service/service/eebus_service.h"

#include <gtest/gtest.h>

#include "mocks/service/api/service_reader_mock.h"
#include "mocks/ship/ship_node/ship_node_mock.h"
#include "mocks/ship/ship_pairing/ship_pairing_mock.h"
#include "mocks/ship/tls_certificate/tls_certificate_mock.h"
#include "mocks/spine/device/device_local_mock.h"
#include "src/common/eebus_arguments.h"
#include "src/common/eebus_device_info.h"
#include "src/common/eebus_malloc.h"
#include "src/common/string_util.h"
#include "src/common/vector.h"
#include "src/ship/ship_node/ship_node.h"
#include "src/spine/device/device_local.h"
#include "src/spine/model/entity_types.h"
#include "src/spine/model/feature_types.h"

using namespace std::literals;

using testing::_;
using testing::Return;

class EebusServiceTestSuite : public testing::Test {
 public:
  void SetUp() override;
  void TearDown() override;

 protected:
  EebusServiceConfig* configuration_;
  EebusServiceObject* service_;
  ServiceReaderMock* service_reader_mock_;
  TlsCertificateMock* tls_certificate_mock_;
  ShipPairingMock* ship_pairing_mock_;
};

static DeviceLocalMock* device_local_mock;

DeviceLocalObject*
DeviceLocalCreate(const EebusDeviceInfo* device_info, const NetworkManagementFeatureSetType* feature_set) {
  UNUSED(device_info);
  UNUSED(feature_set);
  return DEVICE_LOCAL_OBJECT(device_local_mock);
}

static ShipNodeMock* ship_node_mock;

ShipNodeObject* ShipNodeCreate(
    const char* ski,
    const char* role,
    const EebusDeviceInfo* device_info,
    const char* service_name,
    uint16_t port,
    const TlsCertificateObject* ssl_cert,
    ShipNodeReaderObject* ship_node_reader,
    ServiceDetails* local_service_details,
    EebusTrustMode trust_mode
) {
  UNUSED(ski);
  UNUSED(role);
  UNUSED(device_info);
  UNUSED(service_name);
  UNUSED(port);
  UNUSED(ssl_cert);
  UNUSED(ship_node_reader);
  UNUSED(local_service_details);
  UNUSED(trust_mode);
  return SHIP_NODE_OBJECT(ship_node_mock);
}

void EebusServiceTestSuite::SetUp() {
  configuration_ = EebusServiceConfigCreate("vendor", "brand", "model", "serial", "EnergyManagementSystem", 4729);

  tls_certificate_mock_ = TlsCertificateMockCreate();
  service_reader_mock_  = ServiceReaderMockCreate();
  device_local_mock     = DeviceLocalMockCreate();
  ship_node_mock        = ShipNodeMockCreate();
  ship_pairing_mock_    = ShipPairingMockCreate();

  TlsCertificateObject* const tls_cert = TLS_CERTIFICATE_OBJECT(tls_certificate_mock_);
  EXPECT_CALL(*tls_certificate_mock_->gmock, GetSki(tls_cert)).WillOnce(Return("test-ski"));

  service_ = EebusServiceCreate(
      configuration_,
      "client",
      TLS_CERTIFICATE_OBJECT(tls_certificate_mock_),
      SERVICE_READER_OBJECT(service_reader_mock_)
  );
}

void EebusServiceTestSuite::TearDown() {
  EXPECT_CALL(*ship_node_mock->gmock, Destruct(INFO_PROVIDER_OBJECT(ship_node_mock)));
  EXPECT_CALL(*device_local_mock->gmock, Destruct(DEVICE_OBJECT(device_local_mock)));
  EXPECT_CALL(*tls_certificate_mock_->gmock, Destruct(TLS_CERTIFICATE_OBJECT(tls_certificate_mock_)));
  EXPECT_CALL(*ship_pairing_mock_->gmock, Destruct(SHIP_PAIRING_OBJECT(ship_pairing_mock_)));

  EebusServiceDelete(service_);
  service_ = nullptr;
  ShipPairingMockDelete(ship_pairing_mock_);

  EebusServiceConfigDelete(configuration_);

  EXPECT_CALL(*service_reader_mock_->gmock, Destruct(SERVICE_READER_OBJECT(service_reader_mock_)));
  SERVICE_READER_DESTRUCT(SERVICE_READER_OBJECT(service_reader_mock_));
  EEBUS_FREE(service_reader_mock_);
}

TEST_F(EebusServiceTestSuite, eebus_service_service_reader) {
  static constexpr char test_ski[] = "test";

  const Vector* entries = VectorCreate();

  ServiceReaderObject* const sr = SERVICE_READER_OBJECT(service_reader_mock_);
  ServiceReaderGMock& sr_gmock  = *service_reader_mock_->gmock;
  DeviceLocalGMock& dl_gmock    = *device_local_mock->gmock;

  EXPECT_CALL(sr_gmock, OnRemoteServicesUpdate(sr, service_, entries));
  SHIP_NODE_READER_ON_REMOTE_SERVICES_UPDATE(SHIP_NODE_READER_OBJECT(service_), entries);

  EXPECT_CALL(sr_gmock, OnRemoteSkiConnected(sr, service_, test_ski));
  SHIP_NODE_READER_ON_REMOTE_SKI_CONNECTED(SHIP_NODE_READER_OBJECT(service_), test_ski);

  EXPECT_CALL(sr_gmock, OnRemoteSkiDisconnected(sr, service_, test_ski));
  EXPECT_CALL(dl_gmock, RemoveRemoteDeviceConnection(DEVICE_LOCAL_OBJECT(device_local_mock), test_ski));
  SHIP_NODE_READER_ON_REMOTE_SKI_DISCONNECTED(SHIP_NODE_READER_OBJECT(service_), test_ski);

  static constexpr char ship_id[] = "shipid";
  EXPECT_CALL(sr_gmock, OnShipIdUpdate(sr, test_ski, ship_id));
  SHIP_NODE_READER_ON_SHIP_ID_UPDATE(SHIP_NODE_READER_OBJECT(service_), test_ski, ship_id);

  const SmeState state = kSmeStateApproved;
  EXPECT_CALL(sr_gmock, OnShipStateUpdate(sr, test_ski, state));
  SHIP_NODE_READER_ON_SHIP_STATE_UPDATE(SHIP_NODE_READER_OBJECT(service_), test_ski, state);

  EEBUS_SERVICE_SET_PAIRING_POSSIBLE(service_, true);
  EXPECT_EQ(SHIP_NODE_READER_IS_WAITING_FOR_TRUST_ALLOWED(SHIP_NODE_READER_OBJECT(service_), test_ski), true);

  const ServiceDetails* const service_details = EEBUS_SERVICE_GET_LOCAL_SERVICE(service_);
  EXPECT_STREQ(service_details->ski, "test-ski");
  EXPECT_EQ(service_details->ipv4, nullptr);
  EXPECT_STREQ(service_details->ship_id, "brand-serial");
  EXPECT_STREQ(service_details->device_type, "EnergyManagementSystem");
  EXPECT_EQ(service_details->auto_accept, false);
  EXPECT_EQ(service_details->is_trusted, false);
  EXPECT_EQ(service_details->state, kConnectionStateNone);
}

TEST_F(EebusServiceTestSuite, eebus_service_ship_node) {
  static constexpr char test_ski[] = "test";

  ShipNodeObject* const sn = SHIP_NODE_OBJECT(ship_node_mock);
  ShipNodeGMock& sn_gmock  = *ship_node_mock->gmock;

  EXPECT_CALL(sn_gmock, RegisterRemoteSki(sn, test_ski, true));
  EEBUS_SERVICE_REGISTER_REMOTE_SKI(service_, test_ski, true);

  EXPECT_CALL(sn_gmock, CancelPairingWithSki(sn, test_ski));
  EEBUS_SERVICE_CANCEL_PAIRING_WITH_SKI(service_, test_ski);
}

TEST_F(EebusServiceTestSuite, eebus_service_start_stop) {
  EXPECT_CALL(*ship_node_mock->gmock, Start(SHIP_NODE_OBJECT(ship_node_mock)));
  EXPECT_CALL(*device_local_mock->gmock, Start(DEVICE_LOCAL_OBJECT(device_local_mock)));
  EEBUS_SERVICE_START(EEBUS_SERVICE_OBJECT(service_));

  EXPECT_CALL(*ship_node_mock->gmock, Stop(SHIP_NODE_OBJECT(ship_node_mock)));
  EXPECT_CALL(*device_local_mock->gmock, Stop(DEVICE_LOCAL_OBJECT(device_local_mock)));
  EEBUS_SERVICE_STOP(EEBUS_SERVICE_OBJECT(service_));
}

TEST_F(EebusServiceTestSuite, pairing_unavailable) {
  ShipNodeObject* const node = SHIP_NODE_OBJECT(ship_node_mock);
  EXPECT_CALL(*ship_node_mock->gmock, GetShipPairing(node)).Times(7).WillRepeatedly(Return(nullptr));
  ShipPairingRingBuffer ring{};
  EXPECT_FALSE(EEBUS_SERVICE_GET_SHIP_PAIRING_RING_BUFFER(service_, &ring));
  EXPECT_FALSE(EEBUS_SERVICE_SET_SHIP_PAIRING_RING_BUFFER(service_, &ring));
  EXPECT_FALSE(EEBUS_SERVICE_SET_SHIP_PAIRING_SECRET(service_, nullptr, 0));
  EXPECT_FALSE(EEBUS_SERVICE_IS_SHIP_PAIRING_ENABLED(service_));
  EXPECT_FALSE(EEBUS_SERVICE_ACTIVATE_SHIP_PAIRING_ADD_CU(service_));
  EXPECT_FALSE(EEBUS_SERVICE_DEACTIVATE_SHIP_PAIRING_ADD_CU(service_));
  EebusServiceShipPairingStatus status{};
  EXPECT_FALSE(EEBUS_SERVICE_GET_SHIP_PAIRING_STATUS(service_, &status));
}

TEST_F(EebusServiceTestSuite, pairing_activation_is_requested_only_once) {
  ShipPairingObject* const pairing_obj = SHIP_PAIRING_OBJECT(ship_pairing_mock_);
  EXPECT_CALL(*ship_node_mock->gmock, GetShipPairing(SHIP_NODE_OBJECT(ship_node_mock)))
      .WillRepeatedly(Return(pairing_obj));
  EXPECT_CALL(*ship_pairing_mock_->gmock, IsAddCuActivated(pairing_obj)).WillOnce(Return(false)).WillOnce(Return(true));
  EXPECT_CALL(*ship_pairing_mock_->gmock, ActivateAddCu(pairing_obj)).Times(1);
  EXPECT_CALL(*ship_pairing_mock_->gmock, SetMessageExchangeStatusCallback(pairing_obj, _, _)).Times(0);
  EXPECT_TRUE(EEBUS_SERVICE_ACTIVATE_SHIP_PAIRING_ADD_CU(service_));
  EXPECT_TRUE(EEBUS_SERVICE_ACTIVATE_SHIP_PAIRING_ADD_CU(service_));
}

TEST_F(EebusServiceTestSuite, pairing_deactivation_is_requested_only_once) {
  ShipPairingObject* const pairing_obj = SHIP_PAIRING_OBJECT(ship_pairing_mock_);
  EXPECT_CALL(*ship_node_mock->gmock, GetShipPairing(SHIP_NODE_OBJECT(ship_node_mock)))
      .WillRepeatedly(Return(pairing_obj));
  EXPECT_CALL(*ship_pairing_mock_->gmock, IsAddCuActivated(pairing_obj)).WillOnce(Return(true)).WillOnce(Return(false));
  EXPECT_CALL(*ship_pairing_mock_->gmock, DeactivateAddCu(pairing_obj)).Times(1);
  EXPECT_CALL(*ship_pairing_mock_->gmock, SetMessageExchangeStatusCallback(pairing_obj, _, _)).Times(0);
  EXPECT_TRUE(EEBUS_SERVICE_DEACTIVATE_SHIP_PAIRING_ADD_CU(service_));
  EXPECT_TRUE(EEBUS_SERVICE_DEACTIVATE_SHIP_PAIRING_ADD_CU(service_));
}

TEST_F(EebusServiceTestSuite, pairing_peer_trust_and_errors) {
  ShipNodeObject* const node    = SHIP_NODE_OBJECT(ship_node_mock);
  const char* const ship_id     = "peer-id";
  const char* const fingerprint = "peer-fingerprint";
  EXPECT_CALL(*ship_node_mock->gmock, RegisterRemoteFingerprint(node, fingerprint));
  EEBUS_SERVICE_REGISTER_REMOTE_FINGERPRINT(service_, fingerprint);
  EXPECT_CALL(*ship_node_mock->gmock, RegisterRemoteFingerprint(node, nullptr));
  EEBUS_SERVICE_REGISTER_REMOTE_FINGERPRINT(service_, nullptr);
  EXPECT_CALL(*ship_node_mock->gmock, RegisterRemoteFingerprintWithShipId(node, ship_id, fingerprint))
      .WillOnce(Return(kEebusErrorOk))
      .WillOnce(Return(kEebusErrorNotSupported));
  EXPECT_EQ(EEBUS_SERVICE_REGISTER_REMOTE_FINGERPRINT_WITH_SHIP_ID(service_, ship_id, fingerprint), kEebusErrorOk);
  EXPECT_EQ(
      EEBUS_SERVICE_REGISTER_REMOTE_FINGERPRINT_WITH_SHIP_ID(service_, ship_id, fingerprint),
      kEebusErrorNotSupported
  );
  EXPECT_CALL(*ship_node_mock->gmock, UnregisterRemoteFingerprintWithShipId(node, ship_id, fingerprint))
      .WillOnce(Return(kEebusErrorOk))
      .WillOnce(Return(kEebusErrorNotSupported));
  EXPECT_EQ(EEBUS_SERVICE_UNREGISTER_REMOTE_FINGERPRINT_WITH_SHIP_ID(service_, ship_id, fingerprint), kEebusErrorOk);
  EXPECT_EQ(
      EEBUS_SERVICE_UNREGISTER_REMOTE_FINGERPRINT_WITH_SHIP_ID(service_, ship_id, fingerprint),
      kEebusErrorNotSupported
  );
}

TEST_F(EebusServiceTestSuite, restore_ship_pairing_peer_forwards_result) {
  ShipNodeObject* const node = SHIP_NODE_OBJECT(ship_node_mock);
  EXPECT_CALL(
      *ship_node_mock->gmock,
      RestoreShipPairingPeer(node, testing::StrEq("peer-id"), testing::StrEq("fingerprint"))
  )
      .WillOnce(Return(kEebusErrorOk))
      .WillOnce(Return(kEebusErrorInputArgument));
  EXPECT_EQ(EEBUS_SERVICE_RESTORE_SHIP_PAIRING_PEER(service_, "peer-id", "fingerprint"), kEebusErrorOk);
  EXPECT_EQ(EEBUS_SERVICE_RESTORE_SHIP_PAIRING_PEER(service_, "peer-id", "fingerprint"), kEebusErrorInputArgument);
}

TEST_F(EebusServiceTestSuite, pairing_announcement_and_withdrawal) {
  ShipNodeObject* const node = SHIP_NODE_OBJECT(ship_node_mock);
  const ShipPairingEntry entry{};
  EXPECT_CALL(*ship_node_mock->gmock, AnnounceShipPairingRequest(node, &entry))
      .WillOnce(Return(kEebusErrorOk))
      .WillOnce(Return(kEebusErrorNotSupported));
  EXPECT_EQ(EEBUS_SERVICE_ANNOUNCE_SHIP_PAIRING_REQUEST(service_, &entry), kEebusErrorOk);
  EXPECT_EQ(EEBUS_SERVICE_ANNOUNCE_SHIP_PAIRING_REQUEST(service_, &entry), kEebusErrorNotSupported);
  EXPECT_CALL(*ship_node_mock->gmock, AnnounceShipPairingRequest(node, nullptr)).WillOnce(Return(kEebusErrorOk));
  EXPECT_EQ(EEBUS_SERVICE_ANNOUNCE_SHIP_PAIRING_REQUEST(service_, nullptr), kEebusErrorOk);
}
