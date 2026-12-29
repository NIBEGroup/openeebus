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
 * @brief Stubs of the libwebsockets functions used by the lws Websocket, to test it without a network
 */

#ifndef TESTS_UNIT_TESTS_SHIP_WEBSOCKET_WEBSOCKET_LWS_LWS_STUB_H_
#define TESTS_UNIT_TESTS_SHIP_WEBSOCKET_WEBSOCKET_LWS_LWS_STUB_H_

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Sets what the stubs of lws_is_final_fragment() and lws_remaining_packet_payload() report
 * @param is_final True if the received fragment is the final one of the message
 * @param remaining_payload Number of bytes of the fragment that are still to come
 */
void LwsStubSetFragmentState(bool is_final, size_t remaining_payload);

/** What lws_client_connect_via_info() was called with */
typedef struct LwsStubConnectInfo {
  char address[64];
  char host[64];
  char origin[64];
  int port;
} LwsStubConnectInfo;

/**
 * @brief Gives what the stub of lws_client_connect_via_info() was last called with. The stub fails to connect.
 */
LwsStubConnectInfo LwsStubGetConnectInfo(void);

#ifdef __cplusplus
}  // extern "C"
#endif  // __cplusplus

#endif  // TESTS_UNIT_TESTS_SHIP_WEBSOCKET_WEBSOCKET_LWS_LWS_STUB_H_
