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
 * @file ship_message.inc
 * @brief EebusData field configurations and enum look-up tables for all SHIP
 *        message types.  Include exactly once per translation unit.
 */

#include "src/common/eebus_data/eebus_data_bool.h"
#include "src/common/eebus_data/eebus_data_choice.h"
#include "src/common/eebus_data/eebus_data_choice_root.h"
#include "src/common/eebus_data/eebus_data_enum.h"
#include "src/common/eebus_data/eebus_data_list.h"
#include "src/common/eebus_data/eebus_data_numeric.h"
#include "src/common/eebus_data/eebus_data_sequence.h"
#include "src/common/eebus_data/eebus_data_string.h"
#include "src/common/eebus_data/eebus_data_tag.h"
#include "src/ship/model/ship_message.h"

static const EnumMapping connection_hello_phase_lut[] = {
    {"pending", kConnectionHelloPhasePending},
    {  "ready",   kConnectionHelloPhaseReady},
    {"aborted", kConnectionHelloPhaseAborted},
    EEBUS_ENUM_MAPPING_END,
};

static const EnumMapping protocol_handshake_type_lut[] = {
    {"announceMax", kProtocolHandshakeTypeAnnounceMax},
    {     "select",      kProtocolHandshakeTypeSelect},
    EEBUS_ENUM_MAPPING_END,
};

static const EnumMapping message_protocol_format_type_lut[] = {
    { "JSON-UTF8",  kMessageProtocolFormatTypeUTF8},
    {"JSON-UTF16", kMessageProtocolFormatTypeUTF16},
    EEBUS_ENUM_MAPPING_END,
};

static const EnumMapping pin_state_type_lut[] = {
    {"required", kPinStateTypeRequired},
    {"optional", kPinStateTypeOptional},
    {   "pinOk",    kPinStateTypePinOk},
    {    "none",     kPinStateTypeNone},
    EEBUS_ENUM_MAPPING_END,
};

static const EnumMapping pin_input_permission_type_lut[] = {
    {"busy", kPinInputPermissionTypeBusy},
    {  "ok",   kPinInputPermissionTypeOk},
    EEBUS_ENUM_MAPPING_END,
};

static const EnumMapping connection_close_phase_type_lut[] = {
    {"announce", kConnectionClosePhaseTypeAnnounce},
    { "confirm",  kConnectionClosePhaseTypeConfirm},
    EEBUS_ENUM_MAPPING_END,
};

static const EebusDataCfg connection_hello_se_cfg[] = {
    EEBUS_DATA_ENUM("phase", ConnectionHello, phase, connection_hello_phase_lut),
    EEBUS_DATA_UINT32("waiting", ConnectionHello, waiting),
    EEBUS_DATA_BOOL("prolongationRequest", ConnectionHello, prolongation_request),
    EEBUS_DATA_END,
};

static const EebusDataCfg version_se_cfg[] = {
    EEBUS_DATA_UINT8("major", Version, major),
    EEBUS_DATA_UINT8("minor", Version, minor),
    EEBUS_DATA_END,
};

static const EebusDataCfg format_list_element_cfg
    = EEBUS_DATA_LIST_ELEMENT(enum, sizeof(int32_t), message_protocol_format_type_lut);

static const EebusDataCfg formats_se_cfg[] = {
    EEBUS_DATA_LIST("format", MessageProtocolFormats, format, &format_list_element_cfg),
    EEBUS_DATA_END,
};

static const EebusDataCfg message_protocol_handshake_se_cfg[] = {
    EEBUS_DATA_ENUM("handshakeType", MessageProtocolHandshake, handshake_type, protocol_handshake_type_lut),
    EEBUS_DATA_SEQUENCE("version", MessageProtocolHandshake, version, version_se_cfg),
    EEBUS_DATA_SEQUENCE("formats", MessageProtocolHandshake, formats, formats_se_cfg),
    EEBUS_DATA_END,
};

static const EebusDataCfg message_protocol_handshake_error_se_cfg[] = {
    EEBUS_DATA_INT32("error", MessageProtocolHandshakeError, error),
    EEBUS_DATA_END,
};

static const EebusDataCfg connection_pin_state_se_cfg[] = {
    EEBUS_DATA_ENUM("pinState", ConnectionPinState, pin_state, pin_state_type_lut),
    EEBUS_DATA_ENUM("inputPermission", ConnectionPinState, input_permission, pin_input_permission_type_lut),
    EEBUS_DATA_END,
};

static const EebusDataCfg connection_pin_input_se_cfg[] = {
    EEBUS_DATA_STRING("pin", ConnectionPinInput, pin),
    EEBUS_DATA_END,
};

static const EebusDataCfg connection_pin_error_se_cfg[] = {
    EEBUS_DATA_INT32("error", ConnectionPinError, error),
    EEBUS_DATA_END,
};

static const EebusDataCfg ship_header_type_se_cfg[] = {
    EEBUS_DATA_STRING("protocolId", ShipHeaderType, protocol_id),
    EEBUS_DATA_END,
};

static const EebusDataCfg extension_type_se_cfg[] = {
    EEBUS_DATA_STRING("extensionId", ExtensionType, extension_id),
    EEBUS_DATA_STRING("string", ExtensionType, string),
    EEBUS_DATA_END,
};

static const EebusDataCfg data_se_cfg[] = {
    EEBUS_DATA_SEQUENCE("header", Data, header, ship_header_type_se_cfg),
    EEBUS_DATA_SHIP_DATA_PAYLOAD("payload", Data, payload),
    EEBUS_DATA_SEQUENCE("extension", Data, extension, extension_type_se_cfg),
    EEBUS_DATA_END,
};

static const EebusDataCfg access_methods_request_se_cfg[] = {EEBUS_DATA_END};

static const EebusDataCfg dns_se_cfg[] = {
    EEBUS_DATA_STRING("uri", Dns, uri),
    EEBUS_DATA_END,
};

static const EebusDataCfg access_methods_se_cfg[] = {
    EEBUS_DATA_STRING("id", AccessMethods, id),
    EEBUS_DATA_TAG("dnsSd_mDns", AccessMethods, dns_sd_mdns),
    EEBUS_DATA_SEQUENCE("dns", AccessMethods, dns, dns_se_cfg),
    EEBUS_DATA_END,
};

static const EebusDataCfg connection_close_se_cfg[] = {
    EEBUS_DATA_ENUM("phase", ConnectionClose, phase, connection_close_phase_type_lut),
    EEBUS_DATA_UINT32("maxTime", ConnectionClose, max_time),
    EEBUS_DATA_STRING("reason", ConnectionClose, reason),
    EEBUS_DATA_END,
};

static const EebusDataCfg ship_message_type_cfgs[] = {
    EEBUS_DATA_SEQUENCE_ROOT("connectionHello", ConnectionHello, connection_hello_se_cfg),
    EEBUS_DATA_SEQUENCE_ROOT("messageProtocolHandshake", MessageProtocolHandshake, message_protocol_handshake_se_cfg),
    EEBUS_DATA_SEQUENCE_ROOT(
        "messageProtocolHandshakeError",
        MessageProtocolHandshakeError,
        message_protocol_handshake_error_se_cfg
    ),
    EEBUS_DATA_SEQUENCE_ROOT("connectionPinState", ConnectionPinState, connection_pin_state_se_cfg),
    EEBUS_DATA_SEQUENCE_ROOT("connectionPinInput", ConnectionPinInput, connection_pin_input_se_cfg),
    EEBUS_DATA_SEQUENCE_ROOT("connectionPinError", ConnectionPinError, connection_pin_error_se_cfg),
    EEBUS_DATA_SEQUENCE_ROOT("data", Data, data_se_cfg),
    EEBUS_DATA_SEQUENCE_ROOT("accessMethodsRequest", AccessMethodsRequest, access_methods_request_se_cfg),
    EEBUS_DATA_SEQUENCE_ROOT("accessMethods", AccessMethods, access_methods_se_cfg),
    EEBUS_DATA_SEQUENCE_ROOT("connectionClose", ConnectionClose, connection_close_se_cfg),
    EEBUS_DATA_END,
};

static const EebusDataCfg ship_message_choice_cfg = EEBUS_DATA_CHOICE(ShipMessage, value, ship_message_type_cfgs);

static const EebusDataCfg ship_message_root_cfg = EEBUS_DATA_CHOICE_ROOT(ShipMessage, &ship_message_choice_cfg);
