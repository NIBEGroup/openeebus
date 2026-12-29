/**
 * @file
 * @brief SPINE Datagram Command Frame payload Data Configuration
 */

#ifndef SRC_SPINE_MODEL_COMMAND_FRAME_TYPES_INC_
#define SRC_SPINE_MODEL_COMMAND_FRAME_TYPES_INC_

#include <stddef.h>

#include "src/common/eebus_data/eebus_data.h"
#include "src/spine/model/actuator_level_types.inc"
#include "src/spine/model/actuator_switch_types.inc"
#include "src/spine/model/alarm_types.inc"
#include "src/spine/model/bill_types.inc"
#include "src/spine/model/binding_management_types.inc"
#include "src/spine/model/command_frame_types.h"
#include "src/spine/model/data_tunneling_types.inc"
#include "src/spine/model/device_classification_types.inc"
#include "src/spine/model/device_configuration_types.inc"
#include "src/spine/model/device_diagnosis_types.inc"
#include "src/spine/model/direct_control_types.inc"
#include "src/spine/model/electrical_connection_types.inc"
#include "src/spine/model/feature_types.inc"
#include "src/spine/model/function_types.inc"
#include "src/spine/model/hvac_types.inc"
#include "src/spine/model/identification_types.inc"
#include "src/spine/model/incentive_table_types.inc"
#include "src/spine/model/loadcontrol_types.inc"
#include "src/spine/model/measurement_types.inc"
#include "src/spine/model/messaging_types.inc"
#include "src/spine/model/network_management_types.inc"
#include "src/spine/model/node_management_types.inc"
#include "src/spine/model/operating_constraints_types.inc"
#include "src/spine/model/power_sequences_types.inc"
#include "src/spine/model/result_types.inc"
#include "src/spine/model/sensing_types.inc"
#include "src/spine/model/setpoint_types.inc"
#include "src/spine/model/smart_energy_management_ps_types.inc"
#include "src/spine/model/state_information_types.inc"
#include "src/spine/model/subscription_management_types.inc"
#include "src/spine/model/supply_conditions_types.inc"
#include "src/spine/model/tariff_information_types.inc"
#include "src/spine/model/task_management_types.inc"
#include "src/spine/model/threshold_types.inc"
#include "src/spine/model/time_information_types.inc"
#include "src/spine/model/time_series_types.inc"
#include "src/spine/model/timetable_types.inc"
#include "src/spine/model/usecase_information_types.inc"
#include "src/spine/model/version_types.inc"
#include "src/spine/model/smart_energy_management_ps_cfg.h"

static const EnumMapping command_classifier_lut[] = {
    {"read", kCommandClassifierTypeRead},
    {"reply", kCommandClassifierTypeReply},
    {"notify", kCommandClassifierTypeNotify},
    {"write", kCommandClassifierTypeWrite},
    {"call", kCommandClassifierTypeCall},
    {"result", kCommandClassifierTypeResult},
    EEBUS_ENUM_MAPPING_END,
};

static const EebusDataCfg cmd_control_cfg[] = {
    EEBUS_DATA_TAG("delete", CmdControlType, delete_),
    EEBUS_DATA_TAG("partial", CmdControlType, partial),
    EEBUS_DATA_END,
};

// The tables for the choice of the data, selectors and elements of a command. With
// EEBUS_SPINE_MODEL_LPC_MPC_ONLY only the functions of the LPC and MPC use cases are in them, see
// command_frame_types_lpc_mpc.inc. Both files define the same three tables.
#ifdef EEBUS_SPINE_MODEL_LPC_MPC_ONLY
#include "src/spine/model/command_frame_types_lpc_mpc.inc"
#else
#include "src/spine/model/command_frame_types_default.inc"
#endif

static const EebusDataCfg filter_cfg[] = {
    EEBUS_DATA_UINT32("filterId", FilterType, filter_id),
    EEBUS_DATA_SEQUENCE("cmdControl", FilterType, cmd_ctrl, cmd_control_cfg),
    EEBUS_DATA_CHOICE(FilterType, data_selectors_choice, data_selectors_choice_data_cfg),
    EEBUS_DATA_CHOICE(FilterType, data_elements_choice, data_elements_choice_data_cfg),
    EEBUS_DATA_END,
};

static const EebusDataCfg filter_element_data_cfg = EEBUS_DATA_LIST_ELEMENT(sequence, sizeof(FilterType), filter_cfg);

static const EebusDataCfg cmd_cfg[] = {
    EEBUS_DATA_ENUM("function", CmdType, function, function_lut),
    EEBUS_DATA_LIST("filter", CmdType, filter, &filter_element_data_cfg),
    EEBUS_DATA_CHOICE(CmdType, data_choice, data_choice_data_cfg),
    EEBUS_DATA_ABSOLUTE_OR_RELATIVE_TIME("lastUpdateAt", CmdType, last_update_at),
    EEBUS_DATA_STRING("manufacturerSpecificExtension", CmdType, manufacturer_specific_extension),
    EEBUS_DATA_END,
};

#endif  // SRC_SPINE_MODEL_COMMAND_FRAME_TYPES_INC_
