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
 * @brief Node Management Remote internal declarations
 */

#ifndef SRC_SPINE_NODE_MANAGEMENT_NODE_MANAGEMENT_REMOTE_INTERNAL_H_
#define SRC_SPINE_NODE_MANAGEMENT_NODE_MANAGEMENT_REMOTE_INTERNAL_H_

#include "src/spine/api/entity_remote_interface.h"
#include "src/spine/api/events.h"
#include "src/spine/node_management/node_management_remote.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Publish a use case change event for every use case the remote device announced for the entity
 */
void NodeManagementRemotePublishEntityUseCases(
    NodeManagementRemoteObject* self,
    const EntityRemoteObject* entity,
    ElementChangeType change_type
);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_SPINE_NODE_MANAGEMENT_NODE_MANAGEMENT_REMOTE_INTERNAL_H_
