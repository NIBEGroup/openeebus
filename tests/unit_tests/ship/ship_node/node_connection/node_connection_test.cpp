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
#include "src/ship/ship_node/node_connection.h"

#include <gtest/gtest.h>

#include <memory>

#include "src/ship/ship_connection/ship_connection.h"
#include "src/ship/ship_node/node_connection_internal.h"
#include "tests/unit_tests/memory_leak.inc"
#include "tests/unit_tests/mocks/common/eebus_timer/eebus_timer_mock.h"
#include "tests/unit_tests/mocks/ship/ship_connection/ship_connection_mock.h"

static ShipConnectionMock* ship_connection_mock = nullptr;

ShipConnectionObject* ShipConnectionCreate(InfoProviderObject*, ShipRole, const char*, const char*, const char*) {
  ship_connection_mock = ShipConnectionMockCreate();
  return SHIP_CONNECTION_OBJECT(ship_connection_mock);
}

static void NoOpRetryFn(void*) {}

class NodeConnectionTest : public ::testing::Test {
 protected:
  void SetUp() override {
    nc_ = NodeConnectionCreate("test_ski", nullptr, NoOpRetryFn);
    ASSERT_NE(nc_, nullptr);
  }

  void TearDown() override {
    NodeConnectionDelete(nc_);
    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }

  NodeConnectionObject* nc_ = nullptr;
};

TEST_F(NodeConnectionTest, GetSki) {
  EXPECT_STREQ(NODE_CONNECTION_GET_SKI(nc_), "test_ski");
}

TEST_F(NodeConnectionTest, IsAttemptRunningInitiallyFalse) {
  EXPECT_FALSE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));
}

TEST_F(NodeConnectionTest, HandshakeCompleteIdempotent) {
  EXPECT_TRUE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));
  EXPECT_FALSE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));
}

TEST_F(NodeConnectionTest, HandshakeCompleteResetsAttemptCnt) {
  NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_);
  NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_);
  NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_);
  EXPECT_EQ(NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_), 0u);
}

TEST_F(NodeConnectionTest, OnConnectionClosedIncrements) {
  EXPECT_EQ(NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_), 0u);
  EXPECT_EQ(NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_), 3000u);
  EXPECT_FALSE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));
}

TEST_F(NodeConnectionTest, ReleasedApprovalCannotAuthorizeAReplacementAtTheSameAddress) {
  NodeConnection* peer = NODE_CONNECTION(nc_);
  ShipConnectionObject connection{};
  peer->connection          = &connection;
  peer->pending_approval_id = 7;
  EXPECT_TRUE(NodeConnectionHasPendingApproval(peer, &connection, 7));

  EXPECT_EQ(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_), &connection);
  EXPECT_EQ(peer->pending_approval_id, 0u);
  // Model allocator address reuse: a replacement has a new approval token.
  peer->connection          = &connection;
  peer->pending_approval_id = 8;
  EXPECT_FALSE(NodeConnectionHasPendingApproval(peer, &connection, 7));
  EXPECT_TRUE(NodeConnectionHasPendingApproval(peer, &connection, 8));
  NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_);
}

TEST_F(NodeConnectionTest, ClosingUnapprovedConnectionClearsItsTokenWithoutGrantingTrust) {
  NodeConnection* peer = NODE_CONNECTION(nc_);
  ShipConnectionObject connection{};
  peer->connection          = &connection;
  peer->pending_approval_id = 7;
  peer->provisional         = true;

  NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_);

  EXPECT_EQ(peer->pending_approval_id, 0u);
  EXPECT_FALSE(NodeConnectionHasPendingApproval(peer, &connection, 7));
  EXPECT_FALSE(peer->is_trusted);
  EXPECT_TRUE(peer->provisional);
}

TEST_F(NodeConnectionTest, OwnsConnection) {
  ship_connection_mock = nullptr;
  NODE_CONNECTION_SERVER_CONNECT(nc_, nullptr, "ship_id");
  ShipConnectionMockGuard sc_guard{ship_connection_mock};
  ShipConnectionObject* sc = SHIP_CONNECTION_OBJECT(ship_connection_mock);
  ASSERT_NE(sc, nullptr);

  EXPECT_TRUE(NODE_CONNECTION_OWNS_CONNECTION(nc_, sc));

  ShipConnectionObject dummy{};
  EXPECT_FALSE(NODE_CONNECTION_OWNS_CONNECTION(nc_, &dummy));

  ShipConnectionObject* released = NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_);
  EXPECT_EQ(released, SHIP_CONNECTION_OBJECT(ship_connection_mock));
}

TEST_F(NodeConnectionTest, ReleaseShipConnection) {
  ship_connection_mock = nullptr;
  NODE_CONNECTION_SERVER_CONNECT(nc_, nullptr, "ship_id");
  ShipConnectionMockGuard sc_guard{ship_connection_mock};
  ShipConnectionObject* sc = SHIP_CONNECTION_OBJECT(ship_connection_mock);
  ASSERT_NE(sc, nullptr);

  ShipConnectionObject* released = NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_);
  EXPECT_EQ(released, sc);
  EXPECT_EQ(released, SHIP_CONNECTION_OBJECT(ship_connection_mock));
  EXPECT_FALSE(NODE_CONNECTION_OWNS_CONNECTION(nc_, sc));
}

TEST_F(NodeConnectionTest, ClientConnectBusyGuard) {
  ship_connection_mock = nullptr;
  NODE_CONNECTION_SERVER_CONNECT(nc_, nullptr, "ship_id");
  ShipConnectionMockGuard sc_guard{ship_connection_mock};

  EXPECT_TRUE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));

  WebsocketCreatorObject dummy_wsc{nullptr};
  EXPECT_EQ(NODE_CONNECTION_CLIENT_CONNECT(nc_, &dummy_wsc, "ship_id"), kEebusErrorCommunicationBusy);

  ShipConnectionObject* released = NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_);
  EXPECT_EQ(released, SHIP_CONNECTION_OBJECT(ship_connection_mock));
}

// A connection mock the node connection handed back (released or detached): the test owns it from then on.
// Its destructor must run exactly once.
struct ShipConnectionMockDeleter {
  void operator()(ShipConnectionMock* mock) const {
    if (mock != nullptr) {
      EXPECT_CALL(*mock->gmock, Destruct(testing::_)).Times(1);
      ShipConnectionMockDelete(mock);
    }
  }
};

using ShipConnectionMockPtr = std::unique_ptr<ShipConnectionMock, ShipConnectionMockDeleter>;

class NodeConnectionSimopenTest : public NodeConnectionTest {
 protected:
  // Starts our own outbound (client) connection; the mock stays owned by the node connection.
  ShipConnectionObject* StartOutbound() {
    WebsocketCreatorObject dummy_wsc{nullptr};
    ship_connection_mock = nullptr;
    EXPECT_EQ(NODE_CONNECTION_CLIENT_CONNECT(nc_, &dummy_wsc, "ship_id"), kEebusErrorOk);
    return SHIP_CONNECTION_OBJECT(ship_connection_mock);
  }

  ShipConnectionObject* StartInbound() {
    ship_connection_mock = nullptr;
    EXPECT_EQ(NODE_CONNECTION_SERVER_CONNECT(nc_, nullptr, "ship_id"), kEebusErrorOk);
    return SHIP_CONNECTION_OBJECT(ship_connection_mock);
  }

  static ShipConnectionMockPtr Own(ShipConnectionObject* sc) {
    return ShipConnectionMockPtr{SHIP_CONNECTION_MOCK(sc)};
  }

  static ShipConnectionObject* Object(const ShipConnectionMockPtr& mock) {
    return SHIP_CONNECTION_OBJECT(mock.get());
  }
};

TEST_F(NodeConnectionSimopenTest, OutboundInFlightOnlyWhileOurClientHandshakes) {
  EXPECT_FALSE(NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc_));

  StartOutbound();
  EXPECT_TRUE(NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc_));

  EXPECT_TRUE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));
  EXPECT_FALSE(NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc_));

  const auto client{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
}

TEST_F(NodeConnectionSimopenTest, InboundConnectionIsNotAnOutboundAttempt) {
  StartInbound();
  EXPECT_TRUE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));
  EXPECT_FALSE(NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc_));

  const auto inbound{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
}

TEST_F(NodeConnectionSimopenTest, ClosedOutboundIsNoLongerInFlight) {
  StartOutbound();
  const auto client{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
  NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_);
  EXPECT_FALSE(NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc_));
}

TEST_F(NodeConnectionSimopenTest, YieldsOnceThenGivesWay) {
  StartOutbound();
  EXPECT_TRUE(NODE_CONNECTION_SHOULD_YIELD(nc_));
  // the peer is dialing in again while our attempt still has not completed
  EXPECT_FALSE(NODE_CONNECTION_SHOULD_YIELD(nc_));
  EXPECT_FALSE(NODE_CONNECTION_SHOULD_YIELD(nc_));

  const auto client{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
}

TEST_F(NodeConnectionSimopenTest, YieldCountSurvivesOwnAttempts) {
  StartOutbound();
  EXPECT_TRUE(NODE_CONNECTION_SHOULD_YIELD(nc_));
  const auto first{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
  NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_);

  // a new outbound attempt of ours must not make the peer wait again
  StartOutbound();
  EXPECT_FALSE(NODE_CONNECTION_SHOULD_YIELD(nc_));
  const auto second{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
}

TEST_F(NodeConnectionSimopenTest, EstablishedConnectionClearsYieldCount) {
  StartOutbound();
  EXPECT_TRUE(NODE_CONNECTION_SHOULD_YIELD(nc_));
  EXPECT_TRUE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));
  const auto first{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
  NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_);

  StartOutbound();
  EXPECT_TRUE(NODE_CONNECTION_SHOULD_YIELD(nc_));  // a later, genuine collision starts afresh
  const auto second{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
}

TEST_F(NodeConnectionSimopenTest, AcceptedInboundClearsYieldCount) {
  StartOutbound();
  EXPECT_TRUE(NODE_CONNECTION_SHOULD_YIELD(nc_));
  bool was_established{true};
  const auto old_client{Own(NODE_CONNECTION_DETACH_CONNECTION(nc_, &was_established))};
  ASSERT_NE(old_client, nullptr);

  StartInbound();
  const auto inbound{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
  NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_);

  StartOutbound();
  EXPECT_TRUE(NODE_CONNECTION_SHOULD_YIELD(nc_));
  const auto outbound{Own(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_))};
}

TEST_F(NodeConnectionSimopenTest, DetachConnectionTakesTheOutboundInFlightAway) {
  ShipConnectionObject* const sc{StartOutbound()};

  bool was_established{true};
  const auto old_client = Own(NODE_CONNECTION_DETACH_CONNECTION(nc_, &was_established));
  EXPECT_EQ(Object(old_client), sc);
  EXPECT_FALSE(was_established);

  // no longer our client, but the attempt stays marked as running
  EXPECT_FALSE(NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc_));
  EXPECT_TRUE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));
}

TEST_F(NodeConnectionSimopenTest, ServerConnectIgnoresAHandshakeThatTheDetachedClientCompletedMeanwhile) {
  StartOutbound();
  bool was_established{true};
  const auto old_client = Own(NODE_CONNECTION_DETACH_CONNECTION(nc_, &was_established));

  // the old client finishes its handshake before it is stopped: it does not count for its replacement
  EXPECT_TRUE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));

  const auto replacement = Own(StartInbound());
  EXPECT_TRUE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));  // the replacement still completes its own handshake
}

TEST_F(NodeConnectionSimopenTest, DetachConnectionHandsOutTheRunningConnection) {
  ShipConnectionObject* const sc = StartInbound();

  bool was_established{true};
  const auto old_connection = Own(NODE_CONNECTION_DETACH_CONNECTION(nc_, &was_established));
  EXPECT_EQ(Object(old_connection), sc);
  EXPECT_FALSE(was_established);  // still handshaking: the application never heard of it

  // detached, but the attempt stays marked as running so nothing can start meanwhile
  EXPECT_TRUE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));
  EXPECT_FALSE(NODE_CONNECTION_OWNS_CONNECTION(nc_, sc));
  EXPECT_EQ(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_), nullptr);

  // the replacing connection is created as usual
  const auto replacement = Own(StartInbound());
  EXPECT_TRUE(NODE_CONNECTION_OWNS_CONNECTION(nc_, Object(replacement)));
  EXPECT_EQ(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_), Object(replacement));
}

TEST_F(NodeConnectionSimopenTest, DetachingAnEstablishedConnectionLetsTheNextOneBeReportedAgain) {
  StartOutbound();
  EXPECT_TRUE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));
  EXPECT_FALSE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));  // reported once

  bool was_established{false};
  const auto old_connection = Own(NODE_CONNECTION_DETACH_CONNECTION(nc_, &was_established));
  ASSERT_NE(old_connection, nullptr);
  EXPECT_TRUE(was_established);  // the application has to be told it disconnected
  EXPECT_FALSE(NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc_));

  const auto replacement = Own(StartInbound());
  EXPECT_TRUE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));  // the new connection is reported afresh
  EXPECT_EQ(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_), Object(replacement));
}

TEST_F(NodeConnectionSimopenTest, DetachWithoutAConnectionReturnsNothing) {
  bool was_established{true};
  EXPECT_EQ(NODE_CONNECTION_DETACH_CONNECTION(nc_, &was_established), nullptr);
  EXPECT_FALSE(was_established);
}

TEST_F(NodeConnectionSimopenTest, ClearAttemptAfterAFailedReplacementAllowsANewAttempt) {
  StartInbound();
  bool was_established{false};
  const auto old_connection = Own(NODE_CONNECTION_DETACH_CONNECTION(nc_, &was_established));
  ASSERT_NE(old_connection, nullptr);

  NODE_CONNECTION_CLEAR_ATTEMPT(nc_);
  EXPECT_FALSE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));

  const auto outbound = Own(StartOutbound());
  EXPECT_TRUE(NODE_CONNECTION_IS_OUTBOUND_IN_FLIGHT(nc_));
  EXPECT_EQ(NODE_CONNECTION_RELEASE_SHIP_CONNECTION(nc_), Object(outbound));
}

TEST_F(NodeConnectionTest, InboundHandshakeInitiallyFalse) {
  EXPECT_FALSE(NODE_CONNECTION_IS_INBOUND_HANDSHAKE(nc_));
}

TEST_F(NodeConnectionTest, InboundHandshakeStartedAndEnded) {
  NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc_, true);
  EXPECT_TRUE(NODE_CONNECTION_IS_INBOUND_HANDSHAKE(nc_));

  NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc_, false);
  EXPECT_FALSE(NODE_CONNECTION_IS_INBOUND_HANDSHAKE(nc_));
}

TEST_F(NodeConnectionTest, OverlappingInboundHandshakesAreCounted) {
  NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc_, true);
  NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc_, true);

  NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc_, false);
  EXPECT_TRUE(NODE_CONNECTION_IS_INBOUND_HANDSHAKE(nc_));

  NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc_, false);
  EXPECT_FALSE(NODE_CONNECTION_IS_INBOUND_HANDSHAKE(nc_));
}

TEST_F(NodeConnectionTest, InboundHandshakeEndWithoutStartDoesNotGoNegative) {
  NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc_, false);
  EXPECT_FALSE(NODE_CONNECTION_IS_INBOUND_HANDSHAKE(nc_));

  NODE_CONNECTION_ON_INBOUND_HANDSHAKE(nc_, true);
  EXPECT_TRUE(NODE_CONNECTION_IS_INBOUND_HANDSHAKE(nc_));
}

TEST(NodeConnectionTimerTest, DeleteWithArmedTimerNoCrash) {
  NodeConnectionObject* nc = NodeConnectionCreate("ski", nullptr, NoOpRetryFn);
  ASSERT_NE(nc, nullptr);

  NODE_CONNECTION_SCHEDULE_RETRY(nc, 3000);

  EXPECT_NO_FATAL_FAILURE(NodeConnectionDelete(nc));
  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

TEST_F(NodeConnectionTest, CancelPairingRetainsConnectionUntilClose) {
  NODE_CONNECTION_SERVER_CONNECT(nc_, nullptr, "ship_id");
  ShipConnectionMockGuard sc_guard{ship_connection_mock};
  ShipConnectionObject* connection = SHIP_CONNECTION_OBJECT(ship_connection_mock);

  EXPECT_FALSE(NodeConnectionIsPairingCancelled(nc_));
  EXPECT_EQ(NodeConnectionCancelPairing(nc_), connection);
  EXPECT_TRUE(NodeConnectionIsPairingCancelled(nc_));
  EXPECT_TRUE(NODE_CONNECTION_OWNS_CONNECTION(nc_, connection));
  EXPECT_TRUE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));
  EXPECT_FALSE(NODE_CONNECTION_ON_HANDSHAKE_COMPLETE(nc_));

  WebsocketCreatorObject dummy_wsc{nullptr};
  EXPECT_EQ(NODE_CONNECTION_CLIENT_CONNECT(nc_, &dummy_wsc, "ship_id"), kEebusErrorCommunicationBusy);
  EXPECT_EQ(NODE_CONNECTION_SERVER_CONNECT(nc_, &dummy_wsc, "ship_id"), kEebusErrorCommunicationBusy);

  NODE_CONNECTION_ON_CONNECTION_CLOSED(nc_);
  EXPECT_FALSE(NODE_CONNECTION_OWNS_CONNECTION(nc_, connection));
  EXPECT_FALSE(NodeConnectionIsPairingCancelled(nc_));
}

TEST_F(NodeConnectionTest, CancelPairingWithoutConnectionIsIdempotent) {
  NODE_CONNECTION_SCHEDULE_RETRY(nc_, 3000);
  EXPECT_EQ(NodeConnectionCancelPairing(nc_), nullptr);
  EXPECT_EQ(NodeConnectionCancelPairing(nc_), nullptr);
  EXPECT_TRUE(NodeConnectionIsPairingCancelled(nc_));
  EXPECT_FALSE(NODE_CONNECTION_IS_ATTEMPT_RUNNING(nc_));
  NODE_CONNECTION_SCHEDULE_RETRY(nc_, 3000);
}
