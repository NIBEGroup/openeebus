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
#include <gtest/gtest.h>

#include <memory>
#include <string_view>

#include "src/ship/model/ship_message.h"
#include "src/ship/ship_connection/ship_message_deserialize.h"
#include "tests/unit_tests/message_buffer.h"

using namespace std::literals;

using ShipMessageDeserializePtr
    = std::unique_ptr<ShipMessageDeserializeObject, decltype(&ShipMessageDeserializeDelete)>;

TEST(ShipMessageDeserializeAdapterTest, NullInputArgs) {
  ShipMessageDeserializePtr deserialize{ShipMessageDeserializeCreate(nullptr), ShipMessageDeserializeDelete};
  EXPECT_EQ(deserialize.get(), nullptr);
}

TEST(ShipMessageDeserializeTest, SmeHelloParsesControlMessage) {
  ScopedMessageBuffer buf{
      "\001"
      R"({"connectionHello":[{"phase":"ready"}]})"sv
  };
  ShipMessageDeserializePtr deserialize{ShipMessageDeserializeCreate(&buf), ShipMessageDeserializeDelete};

  ASSERT_EQ(SHIP_MESSAGE_DESERIALIZE_GET_VALUE_TYPE(deserialize.get()), kSmeHello);
  const auto* hello = static_cast<const ConnectionHello*>(SHIP_MESSAGE_DESERIALIZE_GET_VALUE(deserialize.get()));
  ASSERT_NE(hello->phase, nullptr);
  EXPECT_EQ(*hello->phase, kConnectionHelloPhaseReady);
  EXPECT_EQ(hello->waiting, nullptr);
  EXPECT_EQ(hello->prolongation_request, nullptr);
}

TEST(ShipMessageDeserializeTest, DataParsesDataMessage) {
  ScopedMessageBuffer buf{
      "\002"
      R"({"data":[{"header":[{"protocolId":"ee1.0"}]},)"
      R"({"payload":{"datagram":[]}}]})"sv
  };
  ShipMessageDeserializePtr deserialize{ShipMessageDeserializeCreate(&buf), ShipMessageDeserializeDelete};

  ASSERT_EQ(SHIP_MESSAGE_DESERIALIZE_GET_VALUE_TYPE(deserialize.get()), kData);
  const auto* data = static_cast<const Data*>(SHIP_MESSAGE_DESERIALIZE_GET_VALUE(deserialize.get()));
  ASSERT_NE(data->header, nullptr);
  EXPECT_STREQ(data->header->protocol_id, "ee1.0");
  ASSERT_NE(data->payload, nullptr);
  EXPECT_STREQ((const char*)data->payload->datagram_buf.data, R"({"datagram":[]})");
  EXPECT_EQ(data->extension, nullptr);
}

TEST(ShipMessageDeserializeTest, SmeCloseParsesEndMessage) {
  ScopedMessageBuffer buf{
      "\003"
      R"({"connectionClose":[{"phase":"announce"}]})"sv
  };
  ShipMessageDeserializePtr deserialize{ShipMessageDeserializeCreate(&buf), ShipMessageDeserializeDelete};

  ASSERT_EQ(SHIP_MESSAGE_DESERIALIZE_GET_VALUE_TYPE(deserialize.get()), kSmeClose);
  const auto* close = static_cast<const ConnectionClose*>(SHIP_MESSAGE_DESERIALIZE_GET_VALUE(deserialize.get()));
  ASSERT_NE(close->phase, nullptr);
  EXPECT_EQ(*close->phase, kConnectionClosePhaseTypeAnnounce);
  EXPECT_EQ(close->max_time, nullptr);
  EXPECT_EQ(close->reason, nullptr);
}
