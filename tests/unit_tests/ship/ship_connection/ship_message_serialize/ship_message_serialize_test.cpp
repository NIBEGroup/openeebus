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

#include "src/common/eebus_malloc.h"
#include "src/ship/ship_connection/ship_message_serialize.h"
#include "tests/unit_tests/ship/ship_connection/ship_message_serialize/buf_data_matcher.h"

using namespace std::literals;

using ShipMessageSerializePtr = std::unique_ptr<ShipMessageSerializeObject, decltype(&ShipMessageSerializeDelete)>;

TEST(ShipMessageSerializeTest, NullInputArgs) {
  ShipMessageSerializePtr s{ShipMessageSerializeCreate(nullptr, kValueUndefined), ShipMessageSerializeDelete};
  EXPECT_EQ(s.get(), nullptr);

  s.reset(ShipMessageSerializeCreate(nullptr, kSmeHello));
  EXPECT_EQ(s.get(), nullptr);

  ConnectionHello hello{};
  s.reset(ShipMessageSerializeCreate(&hello, kValueUndefined));
  EXPECT_EQ(s.get(), nullptr);
}

TEST(ShipMessageSerializeTest, SmeHelloUsesControlFramingByte) {
  ConnectionHelloPhase phase_val{kConnectionHelloPhaseReady};
  ConnectionHello hello{.phase = &phase_val};

  ShipMessageSerializePtr s{ShipMessageSerializeCreate(&hello, kSmeHello), ShipMessageSerializeDelete};
  ASSERT_NE(SHIP_MESSAGE_SERIALIZE_GET_BUFFER(s.get()), nullptr);
  EXPECT_THAT(
      SHIP_MESSAGE_SERIALIZE_GET_BUFFER(s.get()),
      BufDataEq("\001"
                R"({"connectionHello":[{"phase":"ready"}]})"sv)
  );
}

TEST(ShipMessageSerializeTest, DataUsesDataFramingByte) {
  ShipHeaderType hdr{.protocol_id = "ee1.0"};
  ShipDataPayload payload_dg{
      .datagram_buf
      = {.data        = reinterpret_cast<uint8_t*>(const_cast<char*>("{\"datagram\":[]}")),
         .data_size   = 0,
         .deallocator = nullptr}
  };
  Data data{.header = &hdr, .payload = &payload_dg, .extension = nullptr};

  ShipMessageSerializePtr s{ShipMessageSerializeCreate(&data, kData), ShipMessageSerializeDelete};
  ASSERT_NE(SHIP_MESSAGE_SERIALIZE_GET_BUFFER(s.get()), nullptr);
  EXPECT_THAT(
      SHIP_MESSAGE_SERIALIZE_GET_BUFFER(s.get()),
      BufDataEq("\002"
                R"({"data":[{"header":[{"protocolId":"ee1.0"}]},)"
                R"({"payload":{"datagram":[]}}]})"sv)
  );
}

TEST(ShipMessageSerializeTest, SmeCloseUsesEndFramingByte) {
  ConnectionClosePhaseType phase_val{kConnectionClosePhaseTypeAnnounce};
  ConnectionClose close_msg{.phase = &phase_val};

  ShipMessageSerializePtr s{ShipMessageSerializeCreate(&close_msg, kSmeClose), ShipMessageSerializeDelete};
  ASSERT_NE(SHIP_MESSAGE_SERIALIZE_GET_BUFFER(s.get()), nullptr);
  EXPECT_THAT(
      SHIP_MESSAGE_SERIALIZE_GET_BUFFER(s.get()),
      BufDataEq("\003"
                R"({"connectionClose":[{"phase":"announce"}]})"sv)
  );
}
