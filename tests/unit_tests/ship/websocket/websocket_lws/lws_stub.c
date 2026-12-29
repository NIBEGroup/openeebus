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
 * @brief Stubs of the libwebsockets functions used by the lws Websocket
 */

#include "tests/unit_tests/ship/websocket/websocket_lws/lws_stub.h"

#include <libwebsockets.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "src/common/eebus_arguments.h"

static bool is_final_fragment   = true;
static size_t remaining_payload = 0;

static LwsStubConnectInfo connect_info = {0};

void LwsStubSetFragmentState(bool is_final, size_t remaining) {
  is_final_fragment = is_final;
  remaining_payload = remaining;
}

LwsStubConnectInfo LwsStubGetConnectInfo(void) {
  return connect_info;
}

struct lws* lws_client_connect_via_info(const struct lws_client_connect_info* ccinfo) {
  snprintf(connect_info.address, sizeof(connect_info.address), "%s", ccinfo->address);
  snprintf(connect_info.host, sizeof(connect_info.host), "%s", ccinfo->host);
  snprintf(connect_info.origin, sizeof(connect_info.origin), "%s", ccinfo->origin);
  connect_info.port = ccinfo->port;

  return NULL;
}

struct lws_context* lws_create_context(const struct lws_context_creation_info* info) {
  UNUSED(info);

  // A dummy handle, it is not dereferenced
  return (struct lws_context*)&connect_info;
}

int lws_service(struct lws_context* context, int timeout_ms) {
  UNUSED(context);
  UNUSED(timeout_ms);

  return 0;
}

struct lws_context* lws_get_context(const struct lws* wsi) {
  UNUSED(wsi);

  return NULL;
}

void* lws_context_user(struct lws_context* context) {
  UNUSED(context);

  return NULL;
}

void lws_set_log_level(int level, lws_log_emit_t log_emit_function) {
  UNUSED(level);
  UNUSED(log_emit_function);
}

// Splits "scheme://host:port/path" in place, all of its parts have to be there
static void SplitUri(char* uri, const char** scheme, const char** host, int* port, const char** path) {
  char* const host_ptr = strstr(uri, "://") + 3;
  char* const port_ptr = strchr(host_ptr, ':') + 1;
  char* const path_ptr = strchr(port_ptr, '/') + 1;

  *scheme = uri;
  *host   = host_ptr;
  *port   = atoi(port_ptr);
  *path   = path_ptr;

  host_ptr[-3] = '\0';
  port_ptr[-1] = '\0';
}

#if LWS_LIBRARY_VERSION_NUMBER >= 5000000
lws_parse_uri_t* lws_parse_uri_create(const char* uri) {
  static char buf[128];
  static lws_parse_uri_t parsed;
  int port = 0;

  snprintf(buf, sizeof(buf), "%s", uri);
  SplitUri(buf, &parsed.scheme, &parsed.host, &port, &parsed.path);
  parsed.port = (uint16_t)port;

  return &parsed;
}

void lws_parse_uri_destroy(lws_parse_uri_t** parsed) {
  *parsed = NULL;
}
#else
int lws_parse_uri(char* uri, const char** scheme, const char** host, int* port, const char** path) {
  SplitUri(uri, scheme, host, port, path);

  return 0;
}
#endif

int lws_is_final_fragment(struct lws* wsi) {
  UNUSED(wsi);

  return is_final_fragment;
}

size_t lws_remaining_packet_payload(struct lws* wsi) {
  UNUSED(wsi);

  return remaining_payload;
}

int lws_callback_on_writable(struct lws* wsi) {
  UNUSED(wsi);

  return 0;
}

void lws_context_destroy(struct lws_context* context) {
  UNUSED(context);
}

void lws_sul_schedule(struct lws_context* ctx, int tsi, lws_sorted_usec_list_t* sul, sul_cb_t cb, lws_usec_t us) {
  UNUSED(ctx);
  UNUSED(tsi);
  UNUSED(sul);
  UNUSED(cb);
  UNUSED(us);
}

int lws_tls_peer_cert_info(
    struct lws* wsi,
    enum lws_tls_cert_info type,
    union lws_tls_cert_info_results* buf,
    size_t len
) {
  UNUSED(wsi);
  UNUSED(type);
  UNUSED(buf);
  UNUSED(len);

  return -1;
}

int lws_write(struct lws* wsi, unsigned char* buf, size_t len, enum lws_write_protocol protocol) {
  UNUSED(wsi);
  UNUSED(buf);
  UNUSED(len);
  UNUSED(protocol);

  return -1;
}
