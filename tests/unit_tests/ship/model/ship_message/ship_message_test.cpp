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

#include "src/common/string_util.h"
#include "src/ship/model/ship_message.h"
#include "tests/unit_tests/memory_leak.inc"

using ShipMessagePtr = std::unique_ptr<ShipMessage, decltype(&ShipMessageDelete)>;
using CStringPtr     = std::unique_ptr<char, decltype(&StringDelete)>;

struct ShipMessageParseParam {
  std::string_view name{};
  const char* json_in{nullptr};
  MsgValueType expected_type{kValueUndefined};
};

class ShipMessageParseTest : public testing::TestWithParam<ShipMessageParseParam> {
 protected:
  void TearDown() override {
    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }
};

std::ostream& operator<<(std::ostream& os, const ShipMessageParseParam& p) {
  return os << p.name;
}

TEST_P(ShipMessageParseTest, Parse) {
  ShipMessagePtr msg{ShipMessageParse(GetParam().json_in), ShipMessageDelete};
  ASSERT_NE(msg, nullptr);
  EXPECT_EQ(msg->value_type_id, static_cast<int32_t>(GetParam().expected_type));
}

struct ShipMessagePrintUnformattedParam {
  std::string_view name{};
  const char* json_in{nullptr};
};

class ShipMessagePrintUnformattedTest : public testing::TestWithParam<ShipMessagePrintUnformattedParam> {
 protected:
  void TearDown() override {
    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }
};

std::ostream& operator<<(std::ostream& os, const ShipMessagePrintUnformattedParam& p) {
  return os << p.name;
}

TEST_P(ShipMessagePrintUnformattedTest, PrintUnformatted) {
  ShipMessagePtr msg{ShipMessageParse(GetParam().json_in), ShipMessageDelete};
  ASSERT_NE(msg, nullptr);

  CStringPtr s{ShipMessagePrintUnformatted(msg.get()), StringDelete};
  ASSERT_NE(s, nullptr);
  EXPECT_STREQ(s.get(), GetParam().json_in);
}

TEST(ShipMessageTest, ParseNullReturnsNull) {
  EXPECT_EQ(ShipMessageParse(nullptr), nullptr);
}

TEST(ShipMessageTest, PrintNullReturnsNull) {
  EXPECT_EQ(ShipMessagePrintUnformatted(nullptr), nullptr);
}

INSTANTIATE_TEST_SUITE_P(
    SmeHello,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "MissingPhase",
            .json_in       = R"({"connectionHello":[{"waiting":6000}]})",
            .expected_type = kSmeHello,
        },
        ShipMessageParseParam{
            .name          = "PhaseReady",
            .json_in       = R"({"connectionHello":[{"phase":"ready"}]})",
            .expected_type = kSmeHello,
        },
        ShipMessageParseParam{
            .name          = "PhaseReadyWithWaiting",
            .json_in       = R"({"connectionHello":[{"phase":"ready"},{"waiting":6000}]})",
            .expected_type = kSmeHello,
        },
        ShipMessageParseParam{
            .name          = "PhaseAborted",
            .json_in       = R"({"connectionHello":[{"phase":"aborted"}]})",
            .expected_type = kSmeHello,
        },
        ShipMessageParseParam{
            .name          = "PhasePending",
            .json_in       = R"({"connectionHello":[{"phase":"pending"}]})",
            .expected_type = kSmeHello,
        },
        ShipMessageParseParam{
            .name          = "PhasePendingWithProlongationTrue",
            .json_in       = R"({"connectionHello":[{"phase":"pending"},)"
                             R"({"prolongationRequest":true}]})",
            .expected_type = kSmeHello,
        },
        ShipMessageParseParam{
            .name          = "PhasePendingWithProlongationFalse",
            .json_in       = R"({"connectionHello":[{"phase":"pending"},)"
                             R"({"prolongationRequest":false}]})",
            .expected_type = kSmeHello,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    SmeHello,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "MissingPhase",
            .json_in = R"({"connectionHello":[{"waiting":6000}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhaseReady",
            .json_in = R"({"connectionHello":[{"phase":"ready"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhaseReadyWithWaiting",
            .json_in = R"({"connectionHello":[{"phase":"ready"},{"waiting":6000}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhaseAborted",
            .json_in = R"({"connectionHello":[{"phase":"aborted"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhasePending",
            .json_in = R"({"connectionHello":[{"phase":"pending"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhasePendingWithProlongationTrue",
            .json_in = R"({"connectionHello":[{"phase":"pending"},)"
                       R"({"prolongationRequest":true}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhasePendingWithProlongationFalse",
            .json_in = R"({"connectionHello":[{"phase":"pending"},)"
                       R"({"prolongationRequest":false}]})",
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    SmeClose,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "MissingPhase",
            .json_in       = R"({"connectionClose":[]})",
            .expected_type = kSmeClose,
        },
        ShipMessageParseParam{
            .name          = "PhaseAnnounce",
            .json_in       = R"({"connectionClose":[{"phase":"announce"}]})",
            .expected_type = kSmeClose,
        },
        ShipMessageParseParam{
            .name          = "PhaseConfirm",
            .json_in       = R"({"connectionClose":[{"phase":"confirm"}]})",
            .expected_type = kSmeClose,
        },
        ShipMessageParseParam{
            .name          = "PhaseAnnounceWithMaxTime",
            .json_in       = R"({"connectionClose":[{"phase":"announce"},{"maxTime":10000}]})",
            .expected_type = kSmeClose,
        },
        ShipMessageParseParam{
            .name          = "PhaseConfirmWithReason",
            .json_in       = R"({"connectionClose":[{"phase":"confirm"},)"
                             R"({"reason":"Closed by user"}]})",
            .expected_type = kSmeClose,
        },
        ShipMessageParseParam{
            .name          = "PhaseAnnounceWithMaxTimeAndReason",
            .json_in       = R"({"connectionClose":[{"phase":"announce"},{"maxTime":20000},)"
                             R"({"reason":"Unexpected error"}]})",
            .expected_type = kSmeClose,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    SmeClose,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "MissingPhase",
            .json_in = R"({"connectionClose":[]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhaseAnnounce",
            .json_in = R"({"connectionClose":[{"phase":"announce"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhaseConfirm",
            .json_in = R"({"connectionClose":[{"phase":"confirm"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhaseAnnounceWithMaxTime",
            .json_in = R"({"connectionClose":[{"phase":"announce"},{"maxTime":10000}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhaseConfirmWithReason",
            .json_in = R"({"connectionClose":[{"phase":"confirm"},)"
                       R"({"reason":"Closed by user"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PhaseAnnounceWithMaxTimeAndReason",
            .json_in = R"({"connectionClose":[{"phase":"announce"},{"maxTime":20000},)"
                       R"({"reason":"Unexpected error"}]})",
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    AccessMethodsRequest,
    ShipMessageParseTest,
    testing::Values(ShipMessageParseParam{
        .name          = "EmptyRequest",
        .json_in       = R"({"accessMethodsRequest":[]})",
        .expected_type = kSmeConnectionAccessMethodsRequest,
    })
);

INSTANTIATE_TEST_SUITE_P(
    AccessMethodsRequest,
    ShipMessagePrintUnformattedTest,
    testing::Values(ShipMessagePrintUnformattedParam{
        .name    = "EmptyRequest",
        .json_in = R"({"accessMethodsRequest":[]})",
    })
);

INSTANTIATE_TEST_SUITE_P(
    AccessMethods,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "MissingId",
            .json_in       = R"({"accessMethods":[]})",
            .expected_type = kSmeConnectionAccessMethods,
        },
        ShipMessageParseParam{
            .name          = "EmptyId",
            .json_in       = R"({"accessMethods":[{"id":""}]})",
            .expected_type = kSmeConnectionAccessMethods,
        },
        ShipMessageParseParam{
            .name          = "IdOnly",
            .json_in       = R"({"accessMethods":[{"id":"RemoteShipID"}]})",
            .expected_type = kSmeConnectionAccessMethods,
        },
        ShipMessageParseParam{
            .name          = "IdWithDnsSdMdns",
            .json_in       = R"({"accessMethods":[{"id":"RemoteShipID"},{"dnsSd_mDns":[]}]})",
            .expected_type = kSmeConnectionAccessMethods,
        },
        ShipMessageParseParam{
            .name          = "IdWithDnsUri",
            .json_in       = R"({"accessMethods":[{"id":"RemoteShipID"},)"
                             R"({"dns":[{"uri":"wss://DESKTOP-IAKQS71.local:4769"}]}]})",
            .expected_type = kSmeConnectionAccessMethods,
        },
        ShipMessageParseParam{
            .name          = "IdWithDnsSdMdnsAndUri",
            .json_in       = R"({"accessMethods":[{"id":"RemoteShipID"},{"dnsSd_mDns":[]},)"
                             R"({"dns":[{"uri":"wss://DESKTOP-IAKQS71.local:4769"}]}]})",
            .expected_type = kSmeConnectionAccessMethods,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    AccessMethods,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "MissingId",
            .json_in = R"({"accessMethods":[]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "EmptyId",
            .json_in = R"({"accessMethods":[{"id":""}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "IdOnly",
            .json_in = R"({"accessMethods":[{"id":"RemoteShipID"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "IdWithDnsSdMdns",
            .json_in = R"({"accessMethods":[{"id":"RemoteShipID"},{"dnsSd_mDns":[]}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "IdWithDnsUri",
            .json_in = R"({"accessMethods":[{"id":"RemoteShipID"},)"
                       R"({"dns":[{"uri":"wss://DESKTOP-IAKQS71.local:4769"}]}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "IdWithDnsSdMdnsAndUri",
            .json_in = R"({"accessMethods":[{"id":"RemoteShipID"},{"dnsSd_mDns":[]},)"
                       R"({"dns":[{"uri":"wss://DESKTOP-IAKQS71.local:4769"}]}]})",
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ConnectionPinState,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "EmptyObject",
            .json_in       = R"({"connectionPinState":[{}]})",
            .expected_type = kSmeConnectionPinState,
        },
        ShipMessageParseParam{
            .name          = "UnknownPinState",
            .json_in       = R"({"connectionPinState":[{"pinState":"nonrequired"}]})",
            .expected_type = kSmeConnectionPinState,
        },
        ShipMessageParseParam{
            .name          = "Required",
            .json_in       = R"({"connectionPinState":[{"pinState":"required"}]})",
            .expected_type = kSmeConnectionPinState,
        },
        ShipMessageParseParam{
            .name          = "Optional",
            .json_in       = R"({"connectionPinState":[{"pinState":"optional"}]})",
            .expected_type = kSmeConnectionPinState,
        },
        ShipMessageParseParam{
            .name          = "PinOk",
            .json_in       = R"({"connectionPinState":[{"pinState":"pinOk"}]})",
            .expected_type = kSmeConnectionPinState,
        },
        ShipMessageParseParam{
            .name          = "None",
            .json_in       = R"({"connectionPinState":[{"pinState":"none"}]})",
            .expected_type = kSmeConnectionPinState,
        },
        ShipMessageParseParam{
            .name          = "NoneWithInputPermissionBusy",
            .json_in       = R"({"connectionPinState":[{"pinState":"none"},)"
                             R"({"inputPermission":"busy"}]})",
            .expected_type = kSmeConnectionPinState,
        },
        ShipMessageParseParam{
            .name          = "NoneWithInputPermissionOk",
            .json_in       = R"({"connectionPinState":[{"pinState":"none"},)"
                             R"({"inputPermission":"ok"}]})",
            .expected_type = kSmeConnectionPinState,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ConnectionPinState,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "Empty",
            .json_in = R"({"connectionPinState":[]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "Required",
            .json_in = R"({"connectionPinState":[{"pinState":"required"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "Optional",
            .json_in = R"({"connectionPinState":[{"pinState":"optional"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "PinOk",
            .json_in = R"({"connectionPinState":[{"pinState":"pinOk"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "None",
            .json_in = R"({"connectionPinState":[{"pinState":"none"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "NoneWithInputPermissionBusy",
            .json_in = R"({"connectionPinState":[{"pinState":"none"},)"
                       R"({"inputPermission":"busy"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "NoneWithInputPermissionOk",
            .json_in = R"({"connectionPinState":[{"pinState":"none"},)"
                       R"({"inputPermission":"ok"}]})",
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ConnectionPinInput,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "EmptyObject",
            .json_in       = R"({"connectionPinInput":[{}]})",
            .expected_type = kSmeConnectionPinInput,
        },
        ShipMessageParseParam{
            .name          = "ShortPin",
            .json_in       = R"({"connectionPinInput":[{"pin":"7777777"}]})",
            .expected_type = kSmeConnectionPinInput,
        },
        ShipMessageParseParam{
            .name          = "LongPin",
            .json_in       = R"({"connectionPinInput":[{"pin":"11717171717171717"}]})",
            .expected_type = kSmeConnectionPinInput,
        },
        ShipMessageParseParam{
            .name          = "Pin32bit",
            .json_in       = R"({"connectionPinInput":[{"pin":"55AAAAFF"}]})",
            .expected_type = kSmeConnectionPinInput,
        },
        ShipMessageParseParam{
            .name          = "Pin40bit",
            .json_in       = R"({"connectionPinInput":[{"pin":"5555AAAAFF"}]})",
            .expected_type = kSmeConnectionPinInput,
        },
        ShipMessageParseParam{
            .name          = "Pin64bit",
            .json_in       = R"({"connectionPinInput":[{"pin":"ABCD735555AAAAFF"}]})",
            .expected_type = kSmeConnectionPinInput,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ConnectionPinInput,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "Empty",
            .json_in = R"({"connectionPinInput":[]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "ShortPin",
            .json_in = R"({"connectionPinInput":[{"pin":"7777777"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "LongPin",
            .json_in = R"({"connectionPinInput":[{"pin":"11717171717171717"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "Pin32bit",
            .json_in = R"({"connectionPinInput":[{"pin":"55AAAAFF"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "Pin40bit",
            .json_in = R"({"connectionPinInput":[{"pin":"5555AAAAFF"}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "Pin64bit",
            .json_in = R"({"connectionPinInput":[{"pin":"ABCD735555AAAAFF"}]})",
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ConnectionPinError,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "EmptyObject",
            .json_in       = R"({"connectionPinError":[{}]})",
            .expected_type = kSmeConnectionPinError,
        },
        ShipMessageParseParam{
            .name          = "OutOfRangeError",
            .json_in       = R"({"connectionPinError":[{"error":5}]})",
            .expected_type = kSmeConnectionPinError,
        },
        ShipMessageParseParam{
            .name          = "WrongPin",
            .json_in       = R"({"connectionPinError":[{"error":1}]})",
            .expected_type = kSmeConnectionPinError,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ConnectionPinError,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "Empty",
            .json_in = R"({"connectionPinError":[]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "OutOfRangeError",
            .json_in = R"({"connectionPinError":[{"error":5}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "WrongPin",
            .json_in = R"({"connectionPinError":[{"error":1}]})",
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    Data,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "MissingProtocolId",
            .json_in       = R"({"data":[{"header":[]},{"payload":{"datagram":[]}}]})",
            .expected_type = kData,
        },
        ShipMessageParseParam{
            .name          = "MissingPayload",
            .json_in       = R"({"data":[{"header":[{"protocolId":"ee1.0"}]}]})",
            .expected_type = kData,
        },
        ShipMessageParseParam{
            .name          = "BasicDatagramEe10",
            .json_in       = R"({"data":[{"header":[{"protocolId":"ee1.0"}]},)"
                             R"({"payload":{"datagram":[]}}]})",
            .expected_type = kData,
        },
        ShipMessageParseParam{
            .name          = "BasicDatagramEe37WithHeader",
            .json_in       = R"({"data":[{"header":[{"protocolId":"ee3.7"}]},)"
                             R"({"payload":{"datagram":[{"header":[]}]}}]})",
            .expected_type = kData,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    Data,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "MissingProtocolId",
            .json_in = R"({"data":[{"header":[]},{"payload":{"datagram":[]}}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "MissingPayload",
            .json_in = R"({"data":[{"header":[{"protocolId":"ee1.0"}]}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "BasicDatagramEe10",
            .json_in = R"({"data":[{"header":[{"protocolId":"ee1.0"}]},)"
                       R"({"payload":{"datagram":[]}}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "BasicDatagramEe37WithHeader",
            .json_in = R"({"data":[{"header":[{"protocolId":"ee3.7"}]},)"
                       R"({"payload":{"datagram":[{"header":[]}]}}]})",
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ProtocolHandshake,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "MissingHandshakeType",
            .json_in       = R"({"messageProtocolHandshake":[)"
                             R"({"version":[{"major":1},{"minor":0}]},)"
                             R"({"formats":[{"format":["JSON-UTF8"]}]}]})",
            .expected_type = kSmeProtocolHandshake,
        },
        ShipMessageParseParam{
            .name          = "MissingVersion",
            .json_in       = R"({"messageProtocolHandshake":[{"handshakeType":"select"},)"
                             R"({"formats":[{"format":["JSON-UTF8"]}]}]})",
            .expected_type = kSmeProtocolHandshake,
        },
        ShipMessageParseParam{
            .name          = "SelectV1_0WithUTF8",
            .json_in       = R"({"messageProtocolHandshake":[{"handshakeType":"select"},)"
                             R"({"version":[{"major":1},{"minor":0}]},)"
                             R"({"formats":[{"format":["JSON-UTF8"]}]}]})",
            .expected_type = kSmeProtocolHandshake,
        },
        ShipMessageParseParam{
            .name          = "SelectV2_3WithUTF8AndUTF16",
            .json_in       = R"({"messageProtocolHandshake":[{"handshakeType":"select"},)"
                             R"({"version":[{"major":2},{"minor":3}]},)"
                             R"({"formats":[{"format":["JSON-UTF8","JSON-UTF16"]}]}]})",
            .expected_type = kSmeProtocolHandshake,
        },
        ShipMessageParseParam{
            .name          = "SelectV0_1WithEmptyFormats",
            .json_in       = R"({"messageProtocolHandshake":[{"handshakeType":"select"},)"
                             R"({"version":[{"major":0},{"minor":1}]},)"
                             R"({"formats":[]}]})",
            .expected_type = kSmeProtocolHandshake,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ProtocolHandshake,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "MissingHandshakeType",
            .json_in = R"({"messageProtocolHandshake":[)"
                       R"({"version":[{"major":1},{"minor":0}]},)"
                       R"({"formats":[{"format":["JSON-UTF8"]}]}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "MissingVersion",
            .json_in = R"({"messageProtocolHandshake":[{"handshakeType":"select"},)"
                       R"({"formats":[{"format":["JSON-UTF8"]}]}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "SelectV1_0WithUTF8",
            .json_in = R"({"messageProtocolHandshake":[{"handshakeType":"select"},)"
                       R"({"version":[{"major":1},{"minor":0}]},)"
                       R"({"formats":[{"format":["JSON-UTF8"]}]}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "SelectV2_3WithUTF8AndUTF16",
            .json_in = R"({"messageProtocolHandshake":[{"handshakeType":"select"},)"
                       R"({"version":[{"major":2},{"minor":3}]},)"
                       R"({"formats":[{"format":["JSON-UTF8","JSON-UTF16"]}]}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "SelectV0_1WithEmptyFormats",
            .json_in = R"({"messageProtocolHandshake":[{"handshakeType":"select"},)"
                       R"({"version":[{"major":0},{"minor":1}]},)"
                       R"({"formats":[]}]})",
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ProtocolHandshakeError,
    ShipMessageParseTest,
    testing::Values(
        ShipMessageParseParam{
            .name          = "EmptyObject",
            .json_in       = R"({"messageProtocolHandshakeError":[{}]})",
            .expected_type = kSmeProtocolHandshakeError,
        },
        ShipMessageParseParam{
            .name          = "NegativeError",
            .json_in       = R"({"messageProtocolHandshakeError":[{"error":-1}]})",
            .expected_type = kSmeProtocolHandshakeError,
        },
        ShipMessageParseParam{
            .name          = "OutOfRangeError",
            .json_in       = R"({"messageProtocolHandshakeError":[{"error":4}]})",
            .expected_type = kSmeProtocolHandshakeError,
        },
        ShipMessageParseParam{
            .name          = "ErrorRFU",
            .json_in       = R"({"messageProtocolHandshakeError":[{"error":0}]})",
            .expected_type = kSmeProtocolHandshakeError,
        },
        ShipMessageParseParam{
            .name          = "ErrorTimeout",
            .json_in       = R"({"messageProtocolHandshakeError":[{"error":1}]})",
            .expected_type = kSmeProtocolHandshakeError,
        },
        ShipMessageParseParam{
            .name          = "ErrorUnexpectedMessage",
            .json_in       = R"({"messageProtocolHandshakeError":[{"error":2}]})",
            .expected_type = kSmeProtocolHandshakeError,
        },
        ShipMessageParseParam{
            .name          = "ErrorSelectionMismatch",
            .json_in       = R"({"messageProtocolHandshakeError":[{"error":3}]})",
            .expected_type = kSmeProtocolHandshakeError,
        }
    )
);

INSTANTIATE_TEST_SUITE_P(
    ProtocolHandshakeError,
    ShipMessagePrintUnformattedTest,
    testing::Values(
        ShipMessagePrintUnformattedParam{
            .name    = "Empty",
            .json_in = R"({"messageProtocolHandshakeError":[]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "NegativeError",
            .json_in = R"({"messageProtocolHandshakeError":[{"error":-1}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "OutOfRangeError",
            .json_in = R"({"messageProtocolHandshakeError":[{"error":4}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "ErrorRFU",
            .json_in = R"({"messageProtocolHandshakeError":[{"error":0}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "ErrorTimeout",
            .json_in = R"({"messageProtocolHandshakeError":[{"error":1}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "ErrorUnexpectedMessage",
            .json_in = R"({"messageProtocolHandshakeError":[{"error":2}]})",
        },
        ShipMessagePrintUnformattedParam{
            .name    = "ErrorSelectionMismatch",
            .json_in = R"({"messageProtocolHandshakeError":[{"error":3}]})",
        }
    )
);
