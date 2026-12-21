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
 * @brief SHIP client state handling function definitions
 */
#include "src/ship/ship_connection/client.h"

#include "src/common/array_util.h"
#include "src/common/eebus_thread/eebus_thread.h"
#include "src/ship/api/info_provider_interface.h"
#include "src/ship/ship_connection/ship_connection.h"
#include "src/ship/ship_connection/ship_message_deserialize.h"
#include "src/ship/ship_connection/ship_message_serialize.h"

void ClientHandleState(ShipConnection* self) {
  switch (self->sme_state) {
    case kCmiStateClientSend: {
      CmiStateClientSend(self);
      break;
    }

    case kCmiStateClientWait: {
      CmiStateClientWait(self);
      break;
    }

    case kCmiStateClientEvaluate: {
      CmiStateClientEvaluate(self);
      break;
    }

    case kSmeHelloState: {
      // SHIP 13.4.4.1.2: READY "MUST ONLY be entered if the communication partner
      // is already trusted". An untrusted peer waits in PENDING instead.
      if (INFO_PROVIDER_IS_REMOTE_SERVICE_FOR_SKI_PAIRED(self->info_provider, self->remote_ski)) {
        ShipConnectionSetSmeState(self, kSmeHelloStateReadyInit);
      } else {
        ShipConnectionSetSmeState(self, kSmeHelloStatePendingInit);
      }
      break;
    }

    case kSmeHelloStateReadyInit: {
      SmeHelloStateReadyInit(self);
      break;
    }

    case kSmeHelloStateReadyListen: {
      SmeHelloStateReadyListen(self);
      break;
    }

    case kSmeHelloStateReadyTimeout: {
      SmeHelloStateAbort(self);
      break;
    }

    case kSmeHelloStatePendingInit: {
      SmeHelloStatePendingInit(self);
      break;
    }

    case kSmeHelloStatePendingListen: {
      SmeHelloStatePendingListen(self);
      break;
    }

    case kSmeHelloStatePendingTimeout: {
      SmeHelloStatePendingTimeout(self);
      break;
    }

    case kSmeHelloStateOk: {
      ShipConnectionSetSmeState(self, kSmeProtHStateClientInit);
      break;
    }

    case kSmeHelloStateAbort:
    case kSmeHelloStateAbortDone:
    case kSmeHelloStateRemoteAbortDone:
    case kSmeHelloStateRejected: {
      SmeHelloStateAbort(self);
      break;
    }

    case kSmeProtHStateClientInit: {
      SmeProtHandshakeStateClientInit(self);
      break;
    }

    case kSmeProtHStateClientListenChoice: {
      SmeProtHandshakeStateClientListenChoice(self);
      break;
    }

    case kSmeProtHStateClientOk: {
      ShipConnectionSetSmeState(self, kSmePinStateCheckInit);
      break;
    }

    case kSmePinStateCheckInit: {
      SmePinStateCheckInit(self);
      break;
    }

    case kSmePinStateCheckListen: {
      SmePinStateCheckListen(self);
      break;
    }

    case kSmePinStateCheckBusyWait: {
      ShipConnectionSetSmeState(self, kSmePinStateCheckListen);
      break;
    }

    case kSmePinStateCheckOk: {
      ShipConnectionSetSmeState(self, kSmeStateApproved);
      break;
    }

    case kSmeAccessMethodsRequest: {
      // Access Methods Request is done as Data Exchange substate
      break;
    }

    case kSmeStateApproved: {
      SmeStateApproved(self);
      break;
    }

    case kDataExchange: {
      DataExchange(self);
      break;
    }

    case kSmeStateError: {
      break;
    }

    default: {
      EebusThreadSleep(10);
      break;
    }
  }
}

void CmiStateClientSend(ShipConnection* self) {
  MessageBuffer buf = {0};
  MessageBufferInitWithDeallocator(&buf, (uint8_t*)kShipInitMessage, ARRAY_SIZE(kShipInitMessage), NULL);

  if (ShipConnectionSend(self, &buf) == kEebusErrorOk) {
    ShipConnectionSetSmeState(self, kCmiStateClientWait);
  } else {
    ShipConnectionCloseWithError(self, "CMI client send failed");
  }

  MessageBufferRelease(&buf);
}

void CmiStateClientWait(ShipConnection* self) {
  if (ShipConnectionReceive(self, &self->msg, cmiTimeout) == kEebusErrorOk) {
    ShipConnectionSetSmeState(self, kCmiStateClientEvaluate);
  } else {
    ShipConnectionCloseWithError(self, "CMI client wait failed");
  }
}

void CmiStateClientEvaluate(ShipConnection* self) {
  if (ShipConnectionEvaluateInitMsg(&self->msg)) {
    ShipConnectionSetSmeState(self, kSmeHelloState);
  } else {
    ShipConnectionCloseWithError(self, "Invalid init message received");
  }

  MessageBufferRelease(&self->msg);
}

void SmeProtHandshakeStateClientInit(ShipConnection* self) {
  EEBUS_TIMER_STOP(self->wait_for_ready_timer);

  const MessageProtocolHandshake sme_prot_hs = {
      .handshake_type = &(ProtocolHandshakeType){kProtocolHandshakeTypeAnnounceMax},
      .version        = &(Version){
          .major = &(uint8_t){SHIP_PROTOCOL_MAX_SUPPORTED_MAJOR_VERSION},
          .minor = &(uint8_t){SHIP_PROTOCOL_MAX_SUPPORTED_MINOR_VERSION},
      },
      .formats = &(MessageProtocolFormats){
          .format      = (MessageProtocolFormatType*[]){&(MessageProtocolFormatType){kMessageProtocolFormatTypeUTF8}},
          .format_size = 1,
      },
  };

  if (ShipConnectionSerializeAndSendMessage(self, &sme_prot_hs, kSmeProtocolHandshake) != kEebusErrorOk) {
    ShipConnectionCloseWithError(self, "Error serializing protocol handshake ship message");
    return;
  }

  // The Wait-For-Ready timer is set to default timeout value in the next state, during message receive
  ShipConnectionSetSmeState(self, kSmeProtHStateClientListenChoice);
}

static bool HandshakeTypeMatch(const ProtocolHandshakeType* field, ProtocolHandshakeType expected) {
  return (field != NULL) && (*field == expected);
}

static bool VersionFieldMatch(const uint8_t* field, uint8_t expected) {
  return (field != NULL) && (*field == expected);
}

bool SmeProtHandshakeStateMessageCheck(const MessageProtocolHandshake* sme_prot_hs) {
  if (!HandshakeTypeMatch(sme_prot_hs->handshake_type, kProtocolHandshakeTypeSelect)) {
    SHIP_CONNECTION_DEBUG_PRINTF("Invalid protocol handshake response\n");
    return false;
  }

  const Version* const version = sme_prot_hs->version;
  if (version == NULL) {
    SHIP_CONNECTION_DEBUG_PRINTF("Version is missing\n");
    return false;
  }

  if (!VersionFieldMatch(version->major, SHIP_PROTOCOL_MAX_SUPPORTED_MAJOR_VERSION)) {
    SHIP_CONNECTION_DEBUG_PRINTF("Unsupported protocol major version\n");
    return false;
  }

  if (!VersionFieldMatch(version->minor, SHIP_PROTOCOL_MAX_SUPPORTED_MINOR_VERSION)) {
    SHIP_CONNECTION_DEBUG_PRINTF("Unsupported protocol minor version\n");
    return false;
  }

  if (sme_prot_hs->formats == NULL) {
    SHIP_CONNECTION_DEBUG_PRINTF("Formats is missing\n");
    return false;
  }

  const MessageProtocolFormats* const formats = sme_prot_hs->formats;
  if ((formats->format == NULL) || (formats->format_size == 0)) {
    SHIP_CONNECTION_DEBUG_PRINTF("Format is missing\n");
    return false;
  }

  if ((formats->format[0] == NULL) || (*formats->format[0] != kMessageProtocolFormatTypeUTF8)) {
    SHIP_CONNECTION_DEBUG_PRINTF("Unsupported format\n");
    return false;
  }

  return true;
}

EebusError SmeProtHandshakeStateSendMaximumSupportedShipVersion(ShipConnection* self) {
  const MessageProtocolHandshake sme_prot_hs = {
      .handshake_type = &(ProtocolHandshakeType){kProtocolHandshakeTypeSelect},
      .version        = &(Version){
          .major = &(uint8_t){SHIP_PROTOCOL_MAX_SUPPORTED_MAJOR_VERSION},
          .minor = &(uint8_t){SHIP_PROTOCOL_MAX_SUPPORTED_MINOR_VERSION},
      },
      .formats = &(MessageProtocolFormats){
          .format      = (MessageProtocolFormatType*[]){&(MessageProtocolFormatType){kMessageProtocolFormatTypeUTF8}},
          .format_size = 1,
      },
  };

  return ShipConnectionSerializeAndSendMessage(self, &sme_prot_hs, kSmeProtocolHandshake);
}

void SmeProtHandshakeStateClientListenChoice(ShipConnection* self) {
  if (ShipConnectionReceive(self, &self->msg, cmiTimeout) != kEebusErrorOk) {
    SmeProtHandshakeStateAbort(self, kMessageProtocolHandshakeErrorTypeUnexpectedMessage);
    return;
  }

  ShipMessageDeserializeObject* const deserialize = ShipMessageDeserializeCreate(&self->msg);
  MessageBufferRelease(&self->msg);
  if (deserialize == NULL) {
    SmeProtHandshakeStateAbort(self, kMessageProtocolHandshakeErrorTypeUnexpectedMessage);
    return;
  }

  const MsgValueType msg_value_type = SHIP_MESSAGE_DESERIALIZE_GET_VALUE_TYPE(deserialize);
  const MessageProtocolHandshake* const sme_prot_hs
      = (const MessageProtocolHandshake*)SHIP_MESSAGE_DESERIALIZE_GET_VALUE(deserialize);

  if ((msg_value_type == kSmeProtocolHandshake) && (sme_prot_hs != NULL)) {
    EEBUS_TIMER_STOP(self->wait_for_ready_timer);

    if (!SmeProtHandshakeStateMessageCheck(sme_prot_hs)) {
      ShipMessageDeserializeDelete(deserialize);
      SmeProtHandshakeStateAbort(self, kMessageProtocolHandshakeErrorTypeSelectionMismatch);
      return;
    }

    if (SmeProtHandshakeStateSendMaximumSupportedShipVersion(self) != kEebusErrorOk) {
      ShipMessageDeserializeDelete(deserialize);
      ShipConnectionCloseWithError(self, "Error serializing protocol handshake ship message");
      return;
    }

    ShipConnectionSetSmeState(self, kSmeProtHStateClientOk);
  } else {
    SmeProtHandshakeStateAbort(self, kMessageProtocolHandshakeErrorTypeUnexpectedMessage);
  }

  ShipMessageDeserializeDelete(deserialize);
}
