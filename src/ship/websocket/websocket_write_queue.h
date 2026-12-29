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

#ifndef SRC_SHIP_WEBSOCKET_WEBSOCKET_WRITE_QUEUE_H_
#define SRC_SHIP_WEBSOCKET_WEBSOCKET_WRITE_QUEUE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "src/common/eebus_malloc.h"
#include "src/common/eebus_queue/eebus_queue.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Maximum number of outgoing messages queued per websocket connection
 *
 * A write does not wait for room in the queue: when the queue is full the write fails and the SHIP connection is
 * closed. During SPINE discovery between devices with many entities and features, dozens of replies, subscriptions and
 * bindings can be queued at once. The queue preallocates this many WebsocketWriteMessage entries (pointer and size),
 * the payload itself is allocated per queued message. The value can be changed at compile time, see
 * docs/configuration.md.
 */
#ifndef EEBUS_WEBSOCKET_WRITE_QUEUE_SIZE
#define EEBUS_WEBSOCKET_WRITE_QUEUE_SIZE 1024
#endif

/**
 * @brief A message in the write queue
 * @note The queue owns @p data from the moment the message is sent to it successfully until the message is received
 * from it. What the buffer holds is up to the backend, for example the libwebsockets backend keeps LWS_PRE bytes of
 * padding in front of the payload and the lwIP backend keeps the complete frame.
 */
typedef struct WebsocketWriteMessage {
  uint8_t* data;    /**< Heap buffer, released by the queue if the message is not received */
  size_t data_size; /**< Size of @p data in bytes */
} WebsocketWriteMessage;

/**
 * @brief Creates the write queue of a websocket
 * @return The queue, or NULL if it could not be created. The queue releases the data of the messages that are still in
 * it when it is deleted.
 */
EebusQueueObject* WebsocketWriteQueueCreate(void);

/**
 * @brief Deletes the write queue of a websocket and releases the data of the messages that are still in it
 * @param queue Write queue created by WebsocketWriteQueueCreate(), may be NULL
 */
static inline void WebsocketWriteQueueDelete(EebusQueueObject* queue) {
  EebusQueueDelete(queue);
}

/**
 * @brief Queues a message to be written, without waiting for room in the queue
 * @param queue Write queue created by WebsocketWriteQueueCreate()
 * @param data Heap buffer of the message. The queue takes over the buffer only if the call succeeds. On failure the
 * caller still owns it and must release it.
 * @param data_size Size of @p data in bytes
 * @return kEebusErrorOk if the message was queued, otherwise the error of the queue (for example if it is full)
 */
static inline EebusError WebsocketWriteQueueSend(EebusQueueObject* queue, uint8_t* data, size_t data_size) {
  const WebsocketWriteMessage wr_msg = {.data = data, .data_size = data_size};
  return EEBUS_QUEUE_SEND(queue, &wr_msg, 0);
}

/**
 * @brief Takes the next message out of the write queue, without waiting
 * @param queue Write queue created by WebsocketWriteQueueCreate()
 * @param[out] wr_msg The received message. The caller owns @p wr_msg->data and must release it with EEBUS_FREE().
 * @return true if a message was received, false if the queue is empty
 */
static inline bool WebsocketWriteQueueReceive(EebusQueueObject* queue, WebsocketWriteMessage* wr_msg) {
  return EEBUS_QUEUE_RECEIVE(queue, wr_msg, 0) == kEebusErrorOk;
}

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SHIP_WEBSOCKET_WEBSOCKET_WRITE_QUEUE_H_
