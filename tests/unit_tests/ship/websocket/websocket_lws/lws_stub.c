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

#include "src/common/eebus_arguments.h"

static bool is_final_fragment   = true;
static size_t remaining_payload = 0;

void LwsStubSetFragmentState(bool is_final, size_t remaining) {
  is_final_fragment = is_final;
  remaining_payload = remaining;
}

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
