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
 * @brief Websocket base implementation public declarations
 */

#ifndef SRC_SHIP_WEBSOCKET_WEBSOCKET_H_
#define SRC_SHIP_WEBSOCKET_WEBSOCKET_H_

#include "src/common/eebus_malloc.h"
#include "src/ship/api/websocket_interface.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

typedef struct {
  const char* ski;
  const char* fingerprint;
} WebsocketPeerIdentity;

/** @brief Borrowed TLS peer identity. The strings are owned by the WebSocket connection. */
const WebsocketPeerIdentity* WebsocketGetStoredPeerIdentity(const WebsocketObject* self);

static inline void WebsocketDelete(WebsocketObject* self) {
  if (self != NULL) {
    WEBSOCKET_DESTRUCT(self);
    EEBUS_FREE(self);
  }
}

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SHIP_WEBSOCKET_WEBSOCKET_H_
