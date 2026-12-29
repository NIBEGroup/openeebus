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
 * @brief native Websocket Client Creator with URI parameter
 *        implementation (mirrors websocket_client_creator.c)
 */

#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"
#include "src/common/string_util.h"
#include "src/ship/api/tls_certificate_interface.h"
#include "src/ship/api/websocket_creator_interface.h"
#include "src/ship/websocket/native/websocket_client_native.h"
#include "src/ship/websocket/websocket_client_creator.h"
#include "src/ship/websocket/websocket_creator.h"

typedef struct WebsocketClientCreatorNative WebsocketClientCreatorNative;

struct WebsocketClientCreatorNative {
  /** Implements the Websocket Creator Uri Interface */
  WebsocketCreatorObject obj;

  const char* uri;
  const char* address;
  const TlsCertificateObject* tls_cert;
  const char* remote_ski;
  const char* remote_fingerprint;
};

#define WEBSOCKET_CLIENT_CREATOR_NATIVE(obj) ((WebsocketClientCreatorNative*)(obj))

static void Destruct(WebsocketCreatorObject* self);
static WebsocketObject* Create(WebsocketCreatorObject* self, WebsocketCallback cb, void* ctx);

static const WebsocketCreatorInterface websocket_creator_methods = {
    .destruct         = Destruct,
    .create_websocket = Create,
};

static EebusError NativeClientCreatorConstruct(
    WebsocketClientCreatorNative* self,
    const char* uri,
    const char* address,
    const TlsCertificateObject* tls_cert,
    const char* remote_ski,
    const char* remote_fingerprint
);

static EebusError NativeClientCreatorConstruct(
    WebsocketClientCreatorNative* self,
    const char* uri,
    const char* address,
    const TlsCertificateObject* tls_cert,
    const char* remote_ski,
    const char* remote_fingerprint
) {
  // Override "virtual functions table"
  WEBSOCKET_CREATOR_INTERFACE(self) = &websocket_creator_methods;

  self->uri                = NULL;
  self->address            = NULL;
  self->tls_cert           = tls_cert;
  self->remote_ski         = NULL;
  self->remote_fingerprint = NULL;

  // The peer is known by its SKI, by its fingerprint or by both, and the client does not connect to an unknown one
  if (StringIsEmpty(remote_ski) && StringIsEmpty(remote_fingerprint)) {
    return kEebusErrorInputArgumentNull;
  }

  self->uri = StringCopy(uri);
  if (self->uri == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  // StringCopy() gives NULL for NULL, so only a copy that fails for a given value is an error
  self->address = StringCopy(address);
  if ((address != NULL) && (self->address == NULL)) {
    return kEebusErrorMemoryAllocate;
  }

  self->remote_ski = StringCopy(remote_ski);
  if ((remote_ski != NULL) && (self->remote_ski == NULL)) {
    return kEebusErrorMemoryAllocate;
  }

  self->remote_fingerprint = StringCopy(remote_fingerprint);
  if ((remote_fingerprint != NULL) && (self->remote_fingerprint == NULL)) {
    return kEebusErrorMemoryAllocate;
  }

  return kEebusErrorOk;
}

WebsocketCreatorObject*
WebsocketClientCreatorCreate(const char* uri, const TlsCertificateObject* tls_cert, const char* remote_ski) {
  return WebsocketClientCreatorCreateWithFingerprint(uri, NULL, tls_cert, remote_ski, NULL);
}

WebsocketCreatorObject* WebsocketClientCreatorCreateWithFingerprint(
    const char* uri,
    const char* address,
    const TlsCertificateObject* tls_cert,
    const char* remote_ski,
    const char* remote_fingerprint
) {
  WebsocketClientCreatorNative* const websocket_creator
      = (WebsocketClientCreatorNative*)EEBUS_MALLOC(sizeof(WebsocketClientCreatorNative));
  if (websocket_creator == NULL) {
    return NULL;
  }

  if (NativeClientCreatorConstruct(websocket_creator, uri, address, tls_cert, remote_ski, remote_fingerprint)
      != kEebusErrorOk) {
    WebsocketCreatorDelete(WEBSOCKET_CREATOR_OBJECT(websocket_creator));
    return NULL;
  }

  return WEBSOCKET_CREATOR_OBJECT(websocket_creator);
}

static void Destruct(WebsocketCreatorObject* self) {
  WebsocketClientCreatorNative* const wsc = WEBSOCKET_CLIENT_CREATOR_NATIVE(self);
  StringDelete((char*)wsc->uri);
  wsc->uri = NULL;

  StringDelete((char*)wsc->address);
  wsc->address = NULL;

  StringDelete((char*)wsc->remote_ski);
  wsc->remote_ski = NULL;

  StringDelete((char*)wsc->remote_fingerprint);
  wsc->remote_fingerprint = NULL;
}

static WebsocketObject* Create(WebsocketCreatorObject* self, WebsocketCallback cb, void* ctx) {
  WebsocketClientCreatorNative* const wsc = WEBSOCKET_CLIENT_CREATOR_NATIVE(self);
  return WebsocketNativeClientOpen(
      wsc->uri,
      wsc->address,
      wsc->tls_cert,
      wsc->remote_ski,
      wsc->remote_fingerprint,
      cb,
      ctx
  );
}
