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
 * @brief Node Management Detailed Discovery data handling
 */

#include <string.h>

#include "src/common/array_util.h"
#include "src/common/eebus_arguments.h"
#include "src/spine/api/device_local_interface.h"
#include "src/spine/entity/entity.h"
#include "src/spine/entity/entity_remote.h"
#include "src/spine/events/events.h"
#include "src/spine/feature/feature.h"
#include "src/spine/model/command_frame_types.h"
#include "src/spine/model/node_management_types.h"
#include "src/spine/model/specification_version.h"
#include "src/spine/node_management/node_management.h"
#include "src/spine/node_management/node_management_internal.h"
#include "src/spine/node_management/node_management_remote_internal.h"

EebusError RequestDetailedDiscovery(
    NodeManagementObject* self,
    const char* remote_device_addr,
    const char* ski,
    SenderObject* sender,
    ReplyMessageCallback cb,
    void* ctx
) {
  static const uint32_t entity_id        = DEVICE_INFORMATION_ADDRESS_ENTITY_ID;
  static const uint32_t* const entity[1] = {&entity_id};
  static const uint32_t feature          = NODE_MANAGEMENT_FEATURE_ID;

  const FeatureAddressType remote_feature_addr = {
      .device      = remote_device_addr,
      .entity      = entity,
      .entity_size = ARRAY_SIZE(entity),
      .feature     = &feature,
  };

  static const NodeManagementDetailedDiscoveryDataType discovery_data = {0};

  const CmdType cmd = {
      .data_choice         = &discovery_data,
      .data_choice_type_id = kFunctionTypeNodeManagementDetailedDiscoveryData,
  };

  FeatureLocalObject* const fl = FEATURE_LOCAL_OBJECT(self);

  MsgCounterType msg_cnt = 0;
  const EebusError err
      = SEND_READ(sender, FEATURE_GET_ADDRESS(FEATURE_OBJECT(fl)), &remote_feature_addr, &cmd, &msg_cnt);

  if ((err == kEebusErrorOk) && (cb != NULL)) {
    PENDING_REPLY_CONTAINER_ADD(
        FEATURE_LOCAL(fl)->pending_replies,
        msg_cnt,
        &remote_feature_addr,
        kFunctionTypeNodeManagementDetailedDiscoveryData,
        ski,
        cb,
        ctx
    );
  }

  return err;
}

EebusError AddDeviceInfo(NodeManagement* self, NodeManagementDetailedDiscoveryDataType* discovery_data) {
  const DeviceLocalObject* const dl  = FEATURE_LOCAL_GET_DEVICE(FEATURE_LOCAL_OBJECT(self));
  discovery_data->device_information = DEVICE_LOCAL_CREATE_INFORMATION(dl);
  if (discovery_data->device_information == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  return kEebusErrorOk;
}

EebusError AddEntityInfo(NodeManagement* self, NodeManagementDetailedDiscoveryDataType* discovery_data) {
  const DeviceLocalObject* const dl = FEATURE_LOCAL_GET_DEVICE(FEATURE_LOCAL_OBJECT(self));
  const Vector* const entities      = DEVICE_LOCAL_GET_ENTITIES(dl);

  const size_t entity_info_size = sizeof(discovery_data->entity_information[0]) * VectorGetSize(entities);

  const NodeManagementDetailedDiscoveryEntityInformationType** const entity_information
      = (const NodeManagementDetailedDiscoveryEntityInformationType**)EEBUS_MALLOC(entity_info_size);

  discovery_data->entity_information = entity_information;

  if (discovery_data->entity_information == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  discovery_data->entity_information_size = 0;
  for (size_t i = 0; i < VectorGetSize(entities); ++i) {
    const EntityLocalObject* const entity_local = VectorGetElement(entities, i);

    entity_information[i] = ENTITY_LOCAL_CREATE_INFORMATION(entity_local);
    if (entity_information[i] == NULL) {
      return kEebusErrorMemoryAllocate;
    }

    ++discovery_data->entity_information_size;
  }

  return kEebusErrorOk;
}

EebusError AddFeatureInfo(NodeManagement* self, NodeManagementDetailedDiscoveryDataType* discovery_data) {
  const DeviceLocalObject* const dl = FEATURE_LOCAL_GET_DEVICE(FEATURE_LOCAL_OBJECT(self));
  const Vector* const entities      = DEVICE_LOCAL_GET_ENTITIES(dl);

  size_t n = 0;
  for (size_t i = 0; i < VectorGetSize(entities); ++i) {
    const EntityLocalObject* const entity_local = VectorGetElement(entities, i);

    const Vector* const features = ENTITY_LOCAL_GET_FEATURES(entity_local);
    n += VectorGetSize(features);
  }

  const size_t buf_size = sizeof(discovery_data->feature_information[0]) * n;

  const NodeManagementDetailedDiscoveryFeatureInformationType** const feature_information
      = (const NodeManagementDetailedDiscoveryFeatureInformationType**)EEBUS_MALLOC(buf_size);

  discovery_data->feature_information = feature_information;

  if (discovery_data->feature_information == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  discovery_data->feature_information_size = 0;
  for (size_t i = 0; i < VectorGetSize(entities); ++i) {
    const EntityLocalObject* const entity_local = VectorGetElement(entities, i);

    const Vector* const features = ENTITY_LOCAL_GET_FEATURES(entity_local);
    for (size_t j = 0; j < VectorGetSize(features); ++j) {
      const FeatureLocalObject* const feature_local = VectorGetElement(features, j);

      feature_information[discovery_data->feature_information_size] = FEATURE_LOCAL_CREATE_INFORMATION(feature_local);
      if (feature_information[discovery_data->feature_information_size] == NULL) {
        return kEebusErrorMemoryAllocate;
      }

      discovery_data->feature_information_size++;
    }
  }

  return kEebusErrorOk;
}

EebusError AddInfo(NodeManagement* self, NodeManagementDetailedDiscoveryDataType* discovery_data) {
  const EebusError device_info_ret = AddDeviceInfo(self, discovery_data);
  if (device_info_ret != kEebusErrorOk) {
    return device_info_ret;
  }

  const EebusError entity_info_ret = AddEntityInfo(self, discovery_data);
  if (entity_info_ret != kEebusErrorOk) {
    return entity_info_ret;
  }

  const EebusError feature_info_ret = AddFeatureInfo(self, discovery_data);
  if (feature_info_ret != kEebusErrorOk) {
    return feature_info_ret;
  }

  return kEebusErrorOk;
}

// Handle incoming detailed discovery read call
EebusError ProcessReadDetailedDiscoveryData(NodeManagement* self, const Message* msg) {
  NodeManagementDetailedDiscoveryDataType* const discovery_data
      = NodeManagementDetailedDiscoveryDataCreate((const SpecificationVersionType*)&specification_version, 1);
  if (discovery_data == NULL) {
    return kEebusErrorMemoryAllocate;
  }

  if (AddInfo(self, discovery_data) != kEebusErrorOk) {
    NodeManagementDetailedDiscoveryDataDelete(discovery_data);
    return kEebusErrorMemoryAllocate;
  }

  const EebusError err
      = NodeManagementSendReply(self, discovery_data, kFunctionTypeNodeManagementDetailedDiscoveryData, msg);
  NodeManagementDetailedDiscoveryDataDelete(discovery_data);
  return err;
}

static void PublishEntityChange(
    NodeManagement* self,
    EntityRemoteObject* entity,
    ElementChangeType change_type,
    const NodeManagementDetailedDiscoveryDataType* discovery_data
) {
  DeviceRemoteObject* const dr = ENTITY_REMOTE_GET_DEVICE(entity);

  const EventPayload payload = {
      .ski           = DEVICE_REMOTE_GET_SKI(dr),
      .event_type    = kEventTypeEntityChange,
      .change_type   = change_type,
      .device        = dr,
      .entity        = entity,
      .function_data = discovery_data,
      .function_type = kFunctionTypeNodeManagementDetailedDiscoveryData,
  };

  EVENTS_PUBLISH(DEVICE_LOCAL_GET_EVENTS_MANAGER(FEATURE_LOCAL_GET_DEVICE(FEATURE_LOCAL_OBJECT(self))), &payload);
}

EebusError ProcessReplyDetailedDiscoveryData(NodeManagement* self, const Message* msg) {
  DeviceRemoteObject* const dr = msg->device_remote;
  EventsManagerObject* const events_manager
      = DEVICE_LOCAL_GET_EVENTS_MANAGER(FEATURE_LOCAL_GET_DEVICE(FEATURE_LOCAL_OBJECT(self)));

  const NodeManagementDetailedDiscoveryDataType* const discovery_data
      = (const NodeManagementDetailedDiscoveryDataType*)msg->cmd->data_choice;

  if (discovery_data->device_information == NULL) {
    return kEebusErrorInputArgument;
  }

  const NetworkManagementDeviceDescriptionDataType* const device_description
      = discovery_data->device_information->description;
  if (device_description == NULL) {
    return kEebusErrorInputArgument;
  }

  // The remote device is changed only after the whole reply was accepted
  if (!NodeManagementDetailedDiscoveryDataIsValid(discovery_data)) {
    return kEebusErrorInputArgument;
  }

  DEVICE_REMOTE_UPDATE_DEVICE(dr, device_description);

  // Temporary work around
  // Store the feature remote address as all the features are removed from entities
  // within the DEVICE_REMOTE_ADD_ENTITY_AND_FEATURES() call
  FeatureAddressType* feature_remote_addr
      = FeatureAddressCopy(FEATURE_GET_ADDRESS(FEATURE_OBJECT(msg->feature_remote)));
  if (feature_remote_addr == NULL) {
    return kEebusErrorInputArgumentNull;
  }

  const Vector* const entities = DEVICE_REMOTE_ADD_ENTITY_AND_FEATURES(dr, true, discovery_data);
  if (entities == NULL) {
    FeatureAddressDelete(feature_remote_addr);
    return kEebusErrorMemoryAllocate;
  }

  FeatureRemoteObject* const new_remote_feature = DEVICE_REMOTE_GET_FEATURE_WITH_ADDRESS(dr, feature_remote_addr);

  // Publish event for remote device added
  const EventPayload payload = {
      .ski           = DEVICE_REMOTE_GET_SKI(dr),
      .event_type    = kEventTypeDeviceChange,
      .change_type   = kElementChangeAdd,
      .device        = dr,
      .feature       = new_remote_feature,
      .function_data = discovery_data,
      .function_type = kFunctionTypeNodeManagementDetailedDiscoveryData,
  };

  EVENTS_PUBLISH(events_manager, &payload);

  // Publish event for each added remote entity
  for (size_t i = 0; i < VectorGetSize(entities); ++i) {
    EntityRemoteObject* const entity = VectorGetElement(entities, i);
    PublishEntityChange(self, entity, kElementChangeAdd, discovery_data);
  }

  if ((msg->request_header != NULL) && (msg->request_header->msg_cnt_ref != NULL)) {
    const ReplyMessage reply_msg = {
        .msg_cnt_ref    = *msg->request_header->msg_cnt_ref,
        .function_data  = discovery_data,
        .function_type  = kFunctionTypeNodeManagementDetailedDiscoveryData,
        .feature_local  = FEATURE_LOCAL_OBJECT(self),
        .feature_remote = new_remote_feature,
        .entity_remote  = FEATURE_REMOTE_GET_ENTITY(new_remote_feature),
        .device_remote  = dr,
        .ski            = DEVICE_REMOTE_GET_SKI(dr),
    };

    PENDING_REPLY_CONTAINER_PROCESS(self->obj.pending_replies, &reply_msg, kEebusErrorOk);
  }

  FeatureAddressDelete(feature_remote_addr);
  VectorDestruct((Vector*)entities);
  EEBUS_FREE((void*)entities);
  return kEebusErrorOk;
}

static EebusError AddRemoteEntity(
    NodeManagement* self,
    DeviceRemoteObject* dr,
    const NodeManagementDetailedDiscoveryEntityInformationType* entity_info,
    const NodeManagementDetailedDiscoveryDataType* discovery_data
) {
  // Only this entity: the data may list known ones too, and adding those again recreates their features
  const NodeManagementDetailedDiscoveryDataType entity_data = {
      .device_information       = discovery_data->device_information,
      .entity_information       = &entity_info,
      .entity_information_size  = 1,
      .feature_information      = discovery_data->feature_information,
      .feature_information_size = discovery_data->feature_information_size,
  };

  Vector* const entities = (Vector*)DEVICE_REMOTE_ADD_ENTITY_AND_FEATURES(dr, false, &entity_data);
  if (entities == NULL) {
    return kEebusErrorInputArgument;
  }

  EntityRemoteObject* const entity = (EntityRemoteObject*)VectorGetElement(entities, 0);
  VectorDestruct(entities);
  EEBUS_FREE(entities);

  PublishEntityChange(self, entity, kElementChangeAdd, discovery_data);

  // The use cases may have been announced before the entity
  NodeManagementRemotePublishEntityUseCases(DEVICE_REMOTE_GET_NODE_MANAGEMENT(dr), entity, kElementChangeAdd);
  return kEebusErrorOk;
}

static void RemoveRemoteEntity(
    NodeManagement* self,
    DeviceRemoteObject* dr,
    EntityRemoteObject* entity,
    const NodeManagementDetailedDiscoveryDataType* discovery_data
) {
  NodeManagementRemotePublishEntityUseCases(DEVICE_REMOTE_GET_NODE_MANAGEMENT(dr), entity, kElementChangeRemove);
  PublishEntityChange(self, entity, kElementChangeRemove, discovery_data);

  DeviceLocalObject* const dl = FEATURE_LOCAL_GET_DEVICE(FEATURE_LOCAL_OBJECT(self));
  SUBSCRIPTION_MANAGER_REMOVE_ENTITY_SUBSCRIPTIONS(DEVICE_LOCAL_GET_SUBSCRIPTION_MANAGER(dl), entity);
  BINDING_MANAGER_REMOVE_ENTITY_BINDINGS(DEVICE_LOCAL_GET_BINDING_MANAGER(dl), entity);

  const EntityAddressType* const entity_addr = ENTITY_GET_ADDRESS(ENTITY_OBJECT(entity));

  const Vector* const local_entities = DEVICE_LOCAL_GET_ENTITIES(dl);
  for (size_t i = 0; i < VectorGetSize(local_entities); ++i) {
    const Vector* const features = ENTITY_LOCAL_GET_FEATURES((EntityLocalObject*)VectorGetElement(local_entities, i));
    for (size_t j = 0; j < VectorGetSize(features); ++j) {
      FEATURE_LOCAL_CLEAN_REMOTE_ENTITY_CACHES((FeatureLocalObject*)VectorGetElement(features, j), entity_addr);
    }
  }

  DEVICE_REMOTE_RELEASE_ENTITY(dr, entity_addr->entity, entity_addr->entity_size);
  EntityRemoteDelete(entity);
}

static EebusError RemoveRemoteEntityTree(
    NodeManagement* self,
    DeviceRemoteObject* dr,
    const EntityAddressType* root_addr,
    const NodeManagementDetailedDiscoveryDataType* discovery_data
) {
  if (!EntityAddressIsValid(root_addr) || (*root_addr->entity[0] == DEVICE_INFORMATION_ENTITY_ID)) {
    return kEebusErrorInputArgument;
  }

  const char* const device_addr = DEVICE_GET_ADDRESS(DEVICE_OBJECT(dr));
  if ((root_addr->device != NULL) && (device_addr != NULL) && (strcmp(root_addr->device, device_addr) != 0)) {
    return kEebusErrorInputArgument;
  }

  // Backwards, so that the sub-entities go before their parent
  const Vector* const entities = DEVICE_REMOTE_GET_ENTITIES(dr);
  for (size_t i = VectorGetSize(entities); i > 0; --i) {
    EntityRemoteObject* const entity    = (EntityRemoteObject*)VectorGetElement(entities, i - 1);
    const EntityAddressType* const addr = ENTITY_GET_ADDRESS(ENTITY_OBJECT(entity));

    if ((addr->entity_size >= root_addr->entity_size)
        && EntityAddressMatchIds(root_addr, addr->entity, root_addr->entity_size)) {
      RemoveRemoteEntity(self, dr, entity, discovery_data);
    }
  }

  return kEebusErrorOk;
}

static EebusError ProcessEntityChange(
    NodeManagement* self,
    DeviceRemoteObject* dr,
    const NodeManagementDetailedDiscoveryEntityInformationType* entity_info,
    const NodeManagementDetailedDiscoveryDataType* discovery_data
) {
  if ((entity_info == NULL) || (entity_info->description == NULL)) {
    return kEebusErrorInputArgument;
  }

  const EntityAddressType* const entity_addr           = entity_info->description->entity_address;
  const NetworkManagementStateChangeType* const change = entity_info->description->last_state_change;

  // Before the check below, which requires the entity type: a removed entity may be announced without it
  if ((change != NULL) && (*change == kNetworkManagementStateChangeTypeRemoved)) {
    return RemoveRemoteEntityTree(self, dr, entity_addr, discovery_data);
  }

  const EebusError err = DEVICE_REMOTE_CHECK_ENTITY_INFORMATION(dr, false, entity_info);
  if (err != kEebusErrorOk) {
    return err;
  }

  if (DEVICE_REMOTE_GET_ENTITY(dr, entity_addr->entity, entity_addr->entity_size) != NULL) {
    return kEebusErrorOk;
  }

  return AddRemoteEntity(self, dr, entity_info, discovery_data);
}

EebusError ProcessNotifyDetailedDiscoveryData(NodeManagement* self, const Message* msg) {
  DeviceRemoteObject* const dr = msg->device_remote;

  const NodeManagementDetailedDiscoveryDataType* const discovery_data
      = (const NodeManagementDetailedDiscoveryDataType*)msg->cmd->data_choice;

  // Published before processing, so that a notification that can't be processed is reported too
  const EventPayload payload = {
      .ski            = DEVICE_REMOTE_GET_SKI(dr),
      .event_type     = kEventTypeDataChange,
      .change_type    = kElementChangeUpdate,
      .device         = dr,
      .entity         = msg->entity_remote,
      .feature        = msg->feature_remote,
      .function_data  = discovery_data,
      .function_type  = kFunctionTypeNodeManagementDetailedDiscoveryData,
      .cmd_classifier = &msg->cmd_classifier,
  };

  EVENTS_PUBLISH(DEVICE_LOCAL_GET_EVENTS_MANAGER(FEATURE_LOCAL_GET_DEVICE(FEATURE_LOCAL_OBJECT(self))), &payload);

  EebusError result = kEebusErrorOk;
  for (size_t i = 0; i < discovery_data->entity_information_size; ++i) {
    const EebusError err = ProcessEntityChange(self, dr, discovery_data->entity_information[i], discovery_data);
    if (err != kEebusErrorOk) {
      result = err;
    }
  }

  return result;
}

EebusError HandleMsgDetailedDiscoveryData(NodeManagement* self, const Message* msg) {
  const DeviceRemoteObject* const dr = msg->device_remote;
  if ((dr == NULL) || (DEVICE_REMOTE_GET_SENDER(dr) == NULL)) {
    return kEebusErrorInputArgument;
  }

  switch (msg->cmd_classifier) {
    case kCommandClassifierTypeRead: return ProcessReadDetailedDiscoveryData(self, msg);
    case kCommandClassifierTypeReply: return ProcessReplyDetailedDiscoveryData(self, msg);
    case kCommandClassifierTypeNotify: return ProcessNotifyDetailedDiscoveryData(self, msg);
    default: return kEebusErrorNotImplemented;
  }
}
