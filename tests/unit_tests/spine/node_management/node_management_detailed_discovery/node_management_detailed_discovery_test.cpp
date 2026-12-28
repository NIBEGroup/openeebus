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
 * @brief Detailed discovery notifications: a remote device adds and removes entities while it is connected.
 */

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "mocks/ship/ship_connection/data_writer_mock.h"
#include "src/common/array_util.h"
#include "src/spine/api/binding_manager_interface.h"
#include "src/spine/api/device_local_interface.h"
#include "src/spine/api/device_remote_interface.h"
#include "src/spine/api/subscription_manager_interface.h"
#include "src/spine/entity/entity_local.h"
#include "src/spine/model/node_management_types.h"
#include "tests/unit_tests/use_case/use_case_test_fixture.h"

using ::testing::_;
using ::testing::AnyNumber;
using ::testing::ElementsAre;
using ::testing::IsEmpty;

namespace {

// The SKI the fixture connects its remote device with
constexpr char kConnectedSki[] = "0123456789abcdefedcb0123456789abcdefedcb";

constexpr char kRemoteDevice[] = "d:_n:Remote_123456789";

constexpr uint32_t kServerFeatureId = 1;
constexpr uint32_t kClientFeatureId = 2;

std::string Datagram(const std::string& header, const std::string& cmd) {
  return R"({"datagram": [{"header": [
    {"specificationVersion": "1.3.0"},
    {"addressSource": [{"device": "d:_n:Remote_123456789"}, {"entity": [0]}, {"feature": 0}]},
    {"addressDestination": [{"entity": [0]}, {"feature": 0}]},)"
         + header + R"(]}, {"payload": [{"cmd": [[)" + cmd + "]]}]}]}";
}

std::string DiscoveryData(const std::string& entities, const std::string& features) {
  return R"({"nodeManagementDetailedDiscoveryData": [
    {"specificationVersionList": [{"specificationVersion": ["1.3.0"]}]},
    {"deviceInformation": [{"description": [
      {"deviceAddress": [{"device": "d:_n:Remote_123456789"}]},
      {"deviceType": "HeatGenerationSystem"},
      {"networkFeatureSet": "smart"}
    ]}]},
    {"entityInformation": [)"
         + entities + R"(]}, {"featureInformation": [)" + features + "]}]}";
}

// An empty type or change is left out
std::string EntityInfo(
    const std::string& ids,
    const std::string& type,
    const std::string& change = "",
    const std::string& device = kRemoteDevice
) {
  return R"([{"description": [{"entityAddress": [{"device": ")" + device + R"("}, {"entity": )" + ids + "}]}"
         + (type.empty() ? "" : R"(, {"entityType": ")" + type + "\"}")
         + (change.empty() ? "" : R"(, {"lastStateChange": ")" + change + "\"}") + "]}]";
}

std::string FeatureInfo(const std::string& ids, uint32_t id, const std::string& type, const std::string& role) {
  return R"([{"description": [{"featureAddress": [{"device": "d:_n:Remote_123456789"}, {"entity": )" + ids
         + R"(}, {"feature": )" + std::to_string(id) + R"(}]}, {"featureType": ")" + type + R"("}, {"role": ")" + role
         + "\"}]}]";
}

std::string LoadControlFeatures(const std::string& ids) {
  return FeatureInfo(ids, kServerFeatureId, "LoadControl", "server") + ","
         + FeatureInfo(ids, kClientFeatureId, "LoadControl", "client");
}

const std::string kDeviceInformation  = EntityInfo("[0]", "DeviceInformation");
const std::string kDeviceInfoFeatures = FeatureInfo("[0]", 0, "NodeManagement", "special");
const std::string kHeatPumpAdded      = EntityInfo("[1]", "HeatPumpAppliance", "added");

}  // namespace

class NodeManagementDiscoveryNotifyTest : public UseCaseTestFixture {
 protected:
  NodeManagementDiscoveryNotifyTest() : UseCaseTestFixture("EnergyManagementSystem", "HEMS", "123456789") {}

  void SetUpUseCase() override {
    EXPECT_CALL(*data_write_mock_->gmock, WriteMessage(_, _, _)).Times(AnyNumber());

    const uint32_t entity_ids[]{1};
    EntityLocalObject* const entity = EntityLocalCreate(
        device_local_.get(),
        kEntityTypeTypeCEM,
        entity_ids,
        ARRAY_SIZE(entity_ids),
        kHeartbeatTimeout
    );

    local_client_ = ENTITY_LOCAL_ADD_FEATURE_WITH_TYPE_AND_ROLE(entity, kFeatureTypeTypeLoadControl, kRoleTypeClient);
    local_server_ = ENTITY_LOCAL_ADD_FEATURE_WITH_TYPE_AND_ROLE(entity, kFeatureTypeTypeLoadControl, kRoleTypeServer);
    DEVICE_LOCAL_ADD_ENTITY(device_local_.get(), entity);
  }

  void TearDownUseCase() override {}

  // The remote device replies to the detailed discovery with only its DeviceInformation entity
  void SetUp() override {
    UseCaseTestFixture::SetUp();
    HandleMessage(Datagram(
                      R"({"msgCounter": 1}, {"msgCounterReference": 1}, {"cmdClassifier": "reply"})",
                      DiscoveryData(kDeviceInformation, kDeviceInfoFeatures)
    )
                      .c_str());
    EVENTS_SUBSCRIBE(GetEventsManager(), kEventHandlerLevelApplication, RecordEvent, this);
  }

  void TearDown() override {
    EVENTS_UNSUBSCRIBE(GetEventsManager(), kEventHandlerLevelApplication, RecordEvent, this);
    events_ = {};
    UseCaseTestFixture::TearDown();
  }

  EventsManagerObject* GetEventsManager() {
    return DEVICE_LOCAL_GET_EVENTS_MANAGER(device_local_.get());
  }

  DeviceRemoteObject* GetRemoteDevice() {
    return DEVICE_LOCAL_GET_REMOTE_DEVICE_WITH_SKI(device_local_.get(), kConnectedSki);
  }

  EebusError Notify(const std::string& cmd) {
    const std::string header
        = R"({"msgCounter": )" + std::to_string(++msg_counter_) + R"(}, {"cmdClassifier": "notify"})";
    return HandleMessageResult(Datagram(header, cmd).c_str());
  }

  EebusError NotifyDiscovery(const std::string& entities, const std::string& features = "") {
    return Notify(
        R"({"function": "nodeManagementDetailedDiscoveryData"}, {"filter": [[{"cmdControl": [{"partial": []}]}]]},)"
        + DiscoveryData(entities, features)
    );
  }

  // Monitoring of Power Consumption on entity 1
  void NotifyUseCase() {
    EXPECT_EQ(
        Notify(R"({"nodeManagementUseCaseData": [{"useCaseInformation": [[
          {"address": [{"device": "d:_n:Remote_123456789"}, {"entity": [1]}]},
          {"actor": "MonitoredUnit"},
          {"useCaseSupport": [[
            {"useCaseName": "monitoringOfPowerConsumption"},
            {"useCaseVersion": "1.0.0"},
            {"useCaseAvailable": true},
            {"scenarioSupport": [1]}
          ]]}
        ]]}]})"),
        kEebusErrorOk
    );
  }

  FeatureRemoteObject* GetFeature(uint32_t entity_id, uint32_t feature_id) {
    const uint32_t* const ids[]   = {&entity_id};
    const FeatureAddressType addr = {kRemoteDevice, ids, ARRAY_SIZE(ids), &feature_id};
    return DEVICE_REMOTE_GET_FEATURE_WITH_ADDRESS(GetRemoteDevice(), &addr);
  }

  // The entity and use case events since the last call, such as "entity add [1]"
  std::vector<std::string> TakeEvents() {
    return std::exchange(events_, {});
  }

  FeatureLocalObject* local_client_ = nullptr;
  FeatureLocalObject* local_server_ = nullptr;

 private:
  static void RecordEvent(const EventPayload* payload, void* ctx) {
    std::string event;
    if (payload->event_type == kEventTypeEntityChange) {
      event = "entity";
    } else if (payload->event_type == kEventTypeUseCaseChange) {
      event = "use case";
    } else {
      return;
    }

    event += (payload->change_type == kElementChangeAdd) ? " add [" : " remove [";

    const EntityAddressType* const addr = ENTITY_GET_ADDRESS(ENTITY_OBJECT(payload->entity));
    for (size_t i = 0; i < addr->entity_size; ++i) {
      event += ((i > 0) ? "," : "") + std::to_string(*addr->entity[i]);
    }

    static_cast<NodeManagementDiscoveryNotifyTest*>(ctx)->events_.push_back(event + "]");
  }

  std::vector<std::string> events_;
  uint32_t msg_counter_ = 1;
};

TEST_F(NodeManagementDiscoveryNotifyTest, AddsAnEntityWithItsFeatures) {
  EXPECT_EQ(NotifyDiscovery(kHeatPumpAdded, LoadControlFeatures("[1]")), kEebusErrorOk);

  EXPECT_THAT(TakeEvents(), ElementsAre("entity add [1]"));
  EXPECT_NE(GetFeature(1, kServerFeatureId), nullptr);
  EXPECT_NE(GetFeature(1, kClientFeatureId), nullptr);

  NotifyUseCase();
  EXPECT_THAT(TakeEvents(), ElementsAre("use case add [1]"));
}

TEST_F(NodeManagementDiscoveryNotifyTest, PublishesTheUseCasesAnnouncedBeforeTheEntity) {
  NotifyUseCase();
  EXPECT_THAT(TakeEvents(), IsEmpty());

  // The use case is not for the second entity
  NotifyDiscovery(kHeatPumpAdded + "," + EntityInfo("[2]", "Generic", "added"));
  EXPECT_THAT(TakeEvents(), ElementsAre("entity add [1]", "use case add [1]", "entity add [2]"));
}

TEST_F(NodeManagementDiscoveryNotifyTest, KeepsKnownEntities) {
  NotifyDiscovery(kHeatPumpAdded, LoadControlFeatures("[1]"));
  TakeEvents();

  const FeatureRemoteObject* const node_management = GetFeature(0, 0);
  const FeatureRemoteObject* const load_control    = GetFeature(1, kServerFeatureId);

  // The complete data instead of only the change
  const std::string data = DiscoveryData(
      kDeviceInformation + "," + EntityInfo("[1]", "HeatPumpAppliance"),
      kDeviceInfoFeatures + "," + LoadControlFeatures("[1]")
  );
  EXPECT_EQ(Notify(data), kEebusErrorOk);

  EXPECT_THAT(TakeEvents(), IsEmpty());
  EXPECT_EQ(GetFeature(0, 0), node_management);
  EXPECT_EQ(GetFeature(1, kServerFeatureId), load_control);
}

TEST_F(NodeManagementDiscoveryNotifyTest, RemovesAnEntityAfterItsSubEntities) {
  NotifyUseCase();
  NotifyDiscovery(
      kHeatPumpAdded + "," + EntityInfo("[1,3]", "Compressor", "added") + "," + EntityInfo("[2]", "Generic", "added")
  );
  TakeEvents();

  // A removed entity may come without its type
  EXPECT_EQ(NotifyDiscovery(EntityInfo("[1]", "", "removed")), kEebusErrorOk);
  EXPECT_THAT(TakeEvents(), ElementsAre("entity remove [1,3]", "use case remove [1]", "entity remove [1]"));
  EXPECT_EQ(VectorGetSize(DEVICE_REMOTE_GET_ENTITIES(GetRemoteDevice())), 2u);

  NotifyDiscovery(kHeatPumpAdded);
  EXPECT_THAT(TakeEvents(), ElementsAre("entity add [1]", "use case add [1]"));
}

TEST_F(NodeManagementDiscoveryNotifyTest, IgnoresInvalidRemovals) {
  NotifyDiscovery(kHeatPumpAdded);
  TakeEvents();

  EXPECT_NE(NotifyDiscovery(EntityInfo("[0]", "DeviceInformation", "removed")), kEebusErrorOk);
  EXPECT_NE(NotifyDiscovery(EntityInfo("[]", "HeatPumpAppliance", "removed")), kEebusErrorOk);
  EXPECT_NE(NotifyDiscovery(EntityInfo("[1]", "HeatPumpAppliance", "removed", "d:_n:Other")), kEebusErrorOk);
  EXPECT_EQ(NotifyDiscovery(EntityInfo("[5]", "Generic", "removed")), kEebusErrorOk);

  EXPECT_THAT(TakeEvents(), IsEmpty());
  EXPECT_EQ(VectorGetSize(DEVICE_REMOTE_GET_ENTITIES(GetRemoteDevice())), 2u);
}

TEST_F(NodeManagementDiscoveryNotifyTest, AddsTheEntityAfterAnInvalidOne) {
  EXPECT_NE(NotifyDiscovery(EntityInfo("[5]", "", "added") + "," + kHeatPumpAdded), kEebusErrorOk);
  EXPECT_THAT(TakeEvents(), ElementsAre("entity add [1]"));
}

TEST_F(NodeManagementDiscoveryNotifyTest, DoesNotAddAnEntityWithAnInvalidFeature) {
  EXPECT_NE(NotifyDiscovery(kHeatPumpAdded, "[]," + LoadControlFeatures("[1]")), kEebusErrorOk);
  EXPECT_THAT(TakeEvents(), IsEmpty());
}

// The remote device keeps a pointer to its NodeManagement, which must not go away with another entity
TEST_F(NodeManagementDiscoveryNotifyTest, UsesOnlyTheNodeManagementOfTheDeviceInformation) {
  NodeManagementRemoteObject* const node_management = DEVICE_REMOTE_GET_NODE_MANAGEMENT(GetRemoteDevice());

  NotifyDiscovery(kHeatPumpAdded, FeatureInfo("[1]", 3, "NodeManagement", "special"));
  EXPECT_NE(GetFeature(1, 3), nullptr);
  EXPECT_EQ(DEVICE_REMOTE_GET_NODE_MANAGEMENT(GetRemoteDevice()), node_management);
}

// Both directions: ours to the remote features, and those of the remote features to ours
TEST_F(NodeManagementDiscoveryNotifyTest, RemovesTheSubscriptionsAndBindingsOfOnlyTheRemovedEntity) {
  NotifyDiscovery(
      kHeatPumpAdded + "," + EntityInfo("[2]", "Generic", "added"),
      LoadControlFeatures("[1]") + "," + LoadControlFeatures("[2]")
  );

  SubscriptionManagerObject* const subscriptions = DEVICE_LOCAL_GET_SUBSCRIPTION_MANAGER(device_local_.get());
  BindingManagerObject* const bindings           = DEVICE_LOCAL_GET_BINDING_MANAGER(device_local_.get());

  const FeatureAddressType* const local_server_addr = FEATURE_GET_ADDRESS(FEATURE_OBJECT(local_server_));
  const FeatureTypeType type                        = kFeatureTypeTypeLoadControl;

  const auto get_address = [this](uint32_t entity_id, uint32_t feature_id) {
    return FEATURE_GET_ADDRESS(FEATURE_OBJECT(GetFeature(entity_id, feature_id)));
  };

  for (const uint32_t entity_id : {1, 2}) {
    const FeatureAddressType* const server_addr = get_address(entity_id, kServerFeatureId);
    ASSERT_EQ(FEATURE_LOCAL_SUBSCRIBE_TO_REMOTE(local_client_, server_addr), kEebusErrorOk);
    ASSERT_EQ(FEATURE_LOCAL_BIND_TO_REMOTE(local_client_, server_addr), kEebusErrorOk);
  }

  // Only one client can bind to a server feature
  const FeatureAddressType* const client_addr             = get_address(1, kClientFeatureId);
  const SubscriptionManagementRequestCallType subscribe_1 = {client_addr, local_server_addr, &type};
  const SubscriptionManagementRequestCallType subscribe_2
      = {get_address(2, kClientFeatureId), local_server_addr, &type};
  const BindingManagementRequestCallType bind_1 = {client_addr, local_server_addr, &type};
  ASSERT_EQ(SUBSCRIPTION_MANAGER_ADD_SUBSCRIPTION(subscriptions, GetRemoteDevice(), &subscribe_1), kEebusErrorOk);
  ASSERT_EQ(SUBSCRIPTION_MANAGER_ADD_SUBSCRIPTION(subscriptions, GetRemoteDevice(), &subscribe_2), kEebusErrorOk);
  ASSERT_EQ(BINDING_MANAGER_ADD_BINDING(bindings, GetRemoteDevice(), &bind_1), kEebusErrorOk);

  // The addresses of the features are gone with the entity
  const std::unique_ptr<FeatureAddressType, decltype(&FeatureAddressDelete)> removed_server{
      FeatureAddressCopy(get_address(1, kServerFeatureId)),
      FeatureAddressDelete
  };
  const std::unique_ptr<FeatureAddressType, decltype(&FeatureAddressDelete)> removed_client{
      FeatureAddressCopy(client_addr),
      FeatureAddressDelete
  };

  NotifyDiscovery(EntityInfo("[1]", "HeatPumpAppliance", "removed"));

  EXPECT_FALSE(FEATURE_LOCAL_HAS_SUBSCRIPTION_TO_REMOTE(local_client_, removed_server.get()));
  EXPECT_FALSE(FEATURE_LOCAL_HAS_BINDING_TO_REMOTE(local_client_, removed_server.get()));
  EXPECT_FALSE(BINDING_MANAGER_HAS_BINDING(bindings, local_server_addr, removed_client.get()));

  EXPECT_TRUE(FEATURE_LOCAL_HAS_SUBSCRIPTION_TO_REMOTE(local_client_, get_address(2, kServerFeatureId)));
  EXPECT_TRUE(FEATURE_LOCAL_HAS_BINDING_TO_REMOTE(local_client_, get_address(2, kServerFeatureId)));

  const std::unique_ptr<NodeManagementSubscriptionDataType, decltype(&NodeManagementSubscriptionDataDelete)> data{
      SUBSCRIPTION_MANAGER_CREATE_SUBSCRIPTION_DATA(subscriptions, GetRemoteDevice()),
      NodeManagementSubscriptionDataDelete
  };
  ASSERT_EQ(data->subscription_entry_size, 1u);
  EXPECT_EQ(*data->subscription_entry[0]->client_address->entity[0], 2u);
}
