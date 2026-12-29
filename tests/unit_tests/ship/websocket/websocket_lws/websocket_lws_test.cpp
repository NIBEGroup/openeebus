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
 * @brief Unit tests of the libwebsockets Websocket: reassembly of fragmented messages, the handling of a failed
 *        allocation and what the client connects to. libwebsockets is replaced by stubs, no network is used
 */
#include "src/ship/websocket/lws/websocket_internal.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

#include "src/ship/websocket/lws/websocket_client.h"
#include "src/ship/websocket/websocket.h"
#include "tests/unit_tests/memory_leak.inc"
#include "tests/unit_tests/mocks/ship/tls_certificate/tls_certificate_mock.h"
#include "tests/unit_tests/ship/websocket/websocket_lws/lws_stub.h"

class WebsocketLwsReceiveTests : public ::testing::Test {
 protected:
  static void OnMessageRead(WebsocketCallbackType type, const void* in, size_t size, void* ctx) {
    if (type != kWebsocketCallbackTypeRead) {
      return;
    }

    auto* const delivered = static_cast<std::vector<std::string>*>(ctx);
    delivered->push_back(std::string{static_cast<const char*>(in), size});
  }

  void SetUp() override {
    AllocatorFailAfter(-1);
    LwsStubSetFragmentState(true, 0);

    ASSERT_EQ(WebsocketConstruct(&ws_, OnMessageRead, &delivered_), kEebusErrorOk);
    // A dummy handle: WebsocketOnReceive() rejects a NULL wsi, and the stubs never dereference it
    ws_.wsi = reinterpret_cast<struct lws*>(&ws_);
  }

  void TearDown() override {
    WebsocketDestruct(WEBSOCKET_OBJECT(&ws_));
    AllocatorFailAfter(-1);
    EXPECT_EQ(AllocatorLiveCount(), 0u);
  }

  int Receive(const std::string& data, bool is_final) {
    LwsStubSetFragmentState(is_final, 0);
    return WebsocketOnReceive(WEBSOCKET_OBJECT(&ws_), const_cast<char*>(data.data()), data.size());
  }

  Websocket ws_{};
  std::vector<std::string> delivered_;
};

TEST_F(WebsocketLwsReceiveTests, SingleFragmentMessageIsDelivered) {
  EXPECT_EQ(Receive("hello", true), 0);

  ASSERT_EQ(delivered_.size(), 1u);
  EXPECT_EQ(delivered_[0], "hello");
}

TEST_F(WebsocketLwsReceiveTests, FragmentedMessageIsDeliveredWhole) {
  EXPECT_EQ(Receive("hel", false), 0);
  EXPECT_TRUE(delivered_.empty());

  EXPECT_EQ(Receive("lo", true), 0);

  ASSERT_EQ(delivered_.size(), 1u);
  EXPECT_EQ(delivered_[0], "hello");
}

TEST_F(WebsocketLwsReceiveTests, FailedAllocationOfFirstFragmentClosesConnection) {
  AllocatorFailAfter(0);

  EXPECT_EQ(Receive("hel", false), -1);

  AllocatorFailAfter(-1);
  EXPECT_TRUE(delivered_.empty());
  EXPECT_EQ(ws_.buf_tmp, nullptr);
}

TEST_F(WebsocketLwsReceiveTests, FailedAllocationOfLaterFragmentClosesConnectionWithoutDelivery) {
  EXPECT_EQ(Receive("hel", false), 0);

  AllocatorFailAfter(0);
  EXPECT_EQ(Receive("lo", true), -1);

  AllocatorFailAfter(-1);
  EXPECT_TRUE(delivered_.empty());
  EXPECT_EQ(ws_.buf_tmp, nullptr);
  EXPECT_EQ(ws_.buf_tmp_size, 0u);
}

TEST_F(WebsocketLwsReceiveTests, FailedAllocationOfMiddleFragmentDoesNotDeliverIncompleteMessage) {
  EXPECT_EQ(Receive("a", false), 0);

  AllocatorFailAfter(0);
  EXPECT_EQ(Receive("b", false), -1);

  AllocatorFailAfter(-1);
  EXPECT_TRUE(delivered_.empty());
}

class WebsocketLwsClientTests : public ::testing::Test {
 protected:
  void SetUp() override {
    AllocatorFailAfter(-1);
  }

  void TearDown() override {
    EXPECT_EQ(AllocatorLiveCount(), 0u);
  }

  // Opens a client, which fails to connect, and gives what it tried to connect to
  static LwsStubConnectInfo Connect(const char* address) {
    static constexpr const char* kUri = "wss://heat-pump.local:4712/ship/";
    static constexpr const char* kSki = "40c61c3526f271e8e1547851c46f6ea20d4c6f83";

    TlsCertificateMock* const tls_cert = TlsCertificateMockCreate();
    EXPECT_CALL(*tls_cert->gmock, GetCertificate(::testing::_)).Times(::testing::AnyNumber());
    EXPECT_CALL(*tls_cert->gmock, GetCertificateSize(::testing::_)).Times(::testing::AnyNumber());
    EXPECT_CALL(*tls_cert->gmock, GetPrivateKey(::testing::_)).Times(::testing::AnyNumber());
    EXPECT_CALL(*tls_cert->gmock, GetPrivateKeySize(::testing::_)).Times(::testing::AnyNumber());
    EXPECT_CALL(*tls_cert->gmock, Destruct(::testing::_));

    WebsocketObject* const ws = WebsocketClientOpenWithFingerprint(
        kUri,
        address,
        TLS_CERTIFICATE_OBJECT(tls_cert),
        kSki,
        nullptr,
        [](WebsocketCallbackType, const void*, size_t, void*) {},
        nullptr
    );
    EXPECT_NE(ws, nullptr);

    // Waits for the thread of the client
    WebsocketDelete(ws);
    TlsCertificateMockDelete(tls_cert);

    return LwsStubGetConnectInfo();
  }
};

TEST_F(WebsocketLwsClientTests, ConnectsToAddressAndKeepsHostName) {
  const LwsStubConnectInfo info = Connect("192.0.2.10");

  EXPECT_STREQ(info.address, "192.0.2.10");
  EXPECT_STREQ(info.host, "heat-pump.local");
  EXPECT_STREQ(info.origin, "heat-pump.local");
  EXPECT_EQ(info.port, 4712);
}

TEST_F(WebsocketLwsClientTests, ConnectsToHostNameWithoutAddress) {
  const LwsStubConnectInfo info = Connect(nullptr);

  EXPECT_STREQ(info.address, "heat-pump.local");
  EXPECT_STREQ(info.host, "heat-pump.local");
  EXPECT_STREQ(info.origin, "heat-pump.local");
  EXPECT_EQ(info.port, 4712);
}
