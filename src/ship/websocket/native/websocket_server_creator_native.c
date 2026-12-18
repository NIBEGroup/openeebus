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
 * @brief native Websocket Creator with server-connection parameter
 *        implementation (mirrors websocket_server_creator.c)
 */

#include "src/common/eebus_arguments.h"
#include "src/common/eebus_malloc.h"
#include "src/ship/websocket/native/websocket_server_native.h"

typedef struct WebsocketServerCreatorNative WebsocketServerCreatorNative;

struct WebsocketServerCreatorNative {
  /** Implements the Websocket Creator Interface */
  WebsocketCreatorObject obj;
  WebsocketServerNativeObject* ws;  // ownership transfers to Create() on success
};

#define WEBSOCKET_SERVER_CREATOR_NATIVE(obj) ((WebsocketServerCreatorNative*)(obj))

static void Destruct(WebsocketCreatorObject* self);
static WebsocketObject* Create(WebsocketCreatorObject* self, WebsocketCallback cb, void* ctx);

static const WebsocketCreatorInterface websocket_creator_methods = {
    .destruct         = Destruct,
    .create_websocket = Create,
};

static void NativeServerCreatorConstruct(WebsocketServerCreatorNative* self, WebsocketServerNativeObject* ws);

static void NativeServerCreatorConstruct(WebsocketServerCreatorNative* self, WebsocketServerNativeObject* ws) {
  // Override "virtual functions table"
  WEBSOCKET_CREATOR_INTERFACE(self) = &websocket_creator_methods;

  self->ws = ws;
}

WebsocketCreatorObject* WebsocketNativeServerCreatorCreate(WebsocketServerNativeObject* ws) {
  WebsocketServerCreatorNative* const websocket_creator
      = (WebsocketServerCreatorNative*)EEBUS_MALLOC(sizeof(WebsocketServerCreatorNative));
  if (websocket_creator == NULL) {
    return NULL;
  }

  NativeServerCreatorConstruct(websocket_creator, ws);

  return WEBSOCKET_CREATOR_OBJECT(websocket_creator);
}

static void Destruct(WebsocketCreatorObject* self) {
  UNUSED(self);
  // The creator does not own ws: if create_websocket() is never called, the HTTP server deletes the connection
  // (ReapAbandoned())
}

static WebsocketObject* Create(WebsocketCreatorObject* self, WebsocketCallback cb, void* ctx) {
  WebsocketServerCreatorNative* const wsc = WEBSOCKET_SERVER_CREATOR_NATIVE(self);

  if (wsc->ws == NULL) {
    return NULL;  // already created (or never set up)
  }

  WebsocketObject* const result = WebsocketServerNativeAttach(wsc->ws, cb, ctx);
  wsc->ws                       = NULL;  // ownership transferred to the returned WebsocketObject

  return result;
}
