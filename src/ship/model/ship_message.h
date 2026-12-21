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
 * @brief SHIP message types, enumerations, and payload structures.
 */
#ifndef SRC_SHIP_MODEL_SHIP_MESSAGE_H_
#define SRC_SHIP_MODEL_SHIP_MESSAGE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/common/eebus_data/eebus_data_tag_types.h"
#include "src/ship/model/ship_data_payload.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

enum {
  kMsgTypeInit    = 0,
  kMsgTypeControl = 1,
  kMsgTypeData    = 2,
  kMsgTypeEnd     = 3,
};

typedef int32_t MsgType;

enum {
  kValueUndefined = -1,
  kSmeHello       = 0,
  kSmeProtocolHandshake,
  kSmeProtocolHandshakeError,
  kSmeConnectionPinState,
  kSmeConnectionPinInput,
  kSmeConnectionPinError,
  kData,
  kSmeConnectionAccessMethodsRequest,
  kSmeConnectionAccessMethods,
  kSmeClose,
};

typedef int32_t MsgValueType;

#define SHIP_PROTOCOL_ID "ee1.0"
#define SHIP_PROTOCOL_MAX_SUPPORTED_MAJOR_VERSION 1
#define SHIP_PROTOCOL_MAX_SUPPORTED_MINOR_VERSION 0

enum {
  kConnectionHelloPhasePending = 0, /**< "pending" */
  kConnectionHelloPhaseReady   = 1, /**< "ready" */
  kConnectionHelloPhaseAborted = 2, /**< "aborted" */
};

typedef int32_t ConnectionHelloPhase;

typedef struct {
  ConnectionHelloPhase* phase; /**< "phase" */
  uint32_t* waiting;           /**< "waiting" */
  bool* prolongation_request;  /**< "prolongationRequest" */
} ConnectionHello;

typedef int32_t MessageProtocolFormatType;

enum {
  kMessageProtocolFormatTypeUTF8  = 0, /**< "JSON-UTF8" */
  kMessageProtocolFormatTypeUTF16 = 1, /**< "JSON-UTF16" */
};

typedef struct {
  MessageProtocolFormatType** format; /**< "format" */
  size_t format_size;
} MessageProtocolFormats;

enum {
  kProtocolHandshakeTypeAnnounceMax = 0, /**< "announceMax" */
  kProtocolHandshakeTypeSelect      = 1, /**< "select" */
};

typedef int32_t ProtocolHandshakeType;

typedef struct {
  uint8_t* major; /**< "major" */
  uint8_t* minor; /**< "minor" */
} Version;

typedef struct {
  ProtocolHandshakeType* handshake_type; /**< "handshakeType" */
  Version* version;                      /**< "version" */
  MessageProtocolFormats* formats;       /**< "formats" */
} MessageProtocolHandshake;

enum {
  kMessageProtocolHandshakeErrorTypeRFU               = 0,
  kMessageProtocolHandshakeErrorTypeTimeout           = 1,
  kMessageProtocolHandshakeErrorTypeUnexpectedMessage = 2,
  kMessageProtocolHandshakeErrorTypeSelectionMismatch = 3,
};

typedef int32_t MessageProtocolHandshakeErrorType;

typedef struct {
  int32_t* error; /**< "error" */
} MessageProtocolHandshakeError;

enum {
  kPinStateTypeRequired = 0, /**< "required" */
  kPinStateTypeOptional = 1, /**< "optional" */
  kPinStateTypePinOk    = 2, /**< "pinOk" */
  kPinStateTypeNone     = 3, /**< "none" */
};

typedef int32_t PinStateType;

enum {
  kPinInputPermissionTypeBusy = 0, /**< "busy" */
  kPinInputPermissionTypeOk   = 1, /**< "ok" */
};

typedef int32_t PinInputPermissionType;

typedef struct {
  PinStateType* pin_state;                  /**< "pinState" */
  PinInputPermissionType* input_permission; /**< "inputPermission" */
} ConnectionPinState;

typedef struct {
  const char* pin; /**< "pin" — raw hex string */
} ConnectionPinInput;

enum {
  kConnectionPinErrorTypeRfu0     = 0,
  kConnectionPinErrorTypeWrongPin = 1,
  kConnectionPinErrorTypeRfu4     = 4,
};

typedef int32_t ConnectionPinErrorType;

typedef struct {
  int32_t* error; /**< "error" */
} ConnectionPinError;

typedef struct {
  const char* protocol_id; /**< "protocolId" */
} ShipHeaderType;

typedef struct {
  char* extension_id; /**< "extensionId" */
  void* binary;       /**< "binary" — HexBinary (unused) */
  char* string;       /**< "string" */
} ExtensionType;

typedef struct {
  ShipHeaderType* header;   /**< "header" */
  ShipDataPayload* payload; /**< "payload" */
  ExtensionType* extension; /**< "extension" */
} Data;

typedef struct {
  uint8_t unused;
} AccessMethodsRequest;

typedef struct {
  const char* uri; /**< "uri" */
} Dns;

typedef struct {
  const char* id;      /**< "id" */
  TagType dns_sd_mdns; /**< "dnsSd_mDns" — embedded tag */
  Dns* dns;            /**< "dns" */
} AccessMethods;

enum {
  kConnectionClosePhaseTypeAnnounce = 0, /**< "announce" */
  kConnectionClosePhaseTypeConfirm  = 1, /**< "confirm" */
};

typedef int32_t ConnectionClosePhaseType;

enum {
  kConnectionCloseReasonTypeUnspecific        = 0, /**< "unspecific" */
  kConnectionCloseReasonTypeRemovedConnection = 1, /**< "removedConnection" */
};

typedef int32_t ConnectionCloseReasonType;

typedef struct {
  ConnectionClosePhaseType* phase; /**< "phase" */
  uint32_t* max_time;              /**< "maxTime" */
  const char* reason;              /**< "reason" */
} ConnectionClose;

typedef struct ShipMessage ShipMessage;

struct ShipMessage {
  void* value;
  int32_t value_type_id;
};

char* ShipMessagePrintUnformatted(const ShipMessage* ship_msg);
ShipMessage* ShipMessageParse(const char* s);
void ShipMessageDelete(ShipMessage* msg);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SHIP_MODEL_SHIP_MESSAGE_H_
