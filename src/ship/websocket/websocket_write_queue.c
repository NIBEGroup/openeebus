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
 * @brief Queue of messages waiting to be written to a websocket, shared by the libwebsockets and lwIP backends
 */

#include "src/ship/websocket/websocket_write_queue.h"

#include "src/common/eebus_malloc.h"

/** Number of messages that can wait to be written, a further write is refused until the writer has caught up */
static const size_t kWriteQueueSize = EEBUS_WEBSOCKET_WRITE_QUEUE_SIZE;

static void WebsocketWriteMessageRelease(void* msg);

EebusQueueObject* WebsocketWriteQueueCreate(void) {
  return EebusQueueCreate(kWriteQueueSize, sizeof(WebsocketWriteMessage), WebsocketWriteMessageRelease);
}

static void WebsocketWriteMessageRelease(void* msg) {
  WebsocketWriteMessage* const wr_msg = (WebsocketWriteMessage*)msg;
  if (wr_msg != NULL) {
    EEBUS_FREE(wr_msg->data);
    wr_msg->data      = NULL;
    wr_msg->data_size = 0;
  }
}
