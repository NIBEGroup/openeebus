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
 * @brief EEEBUS Data Choice
 */

#ifndef SRC_COMMON_EEBUS_DATA_EEBUS_DATA_CHOICE_H_
#define SRC_COMMON_EEBUS_DATA_EEBUS_DATA_CHOICE_H_

#include "src/common/api/eebus_data_interface.h"
#include "src/common/eebus_data/eebus_data_simple.h"
#include "src/common/eebus_data/eebus_data_stub.h"
#include "src/common/struct_util.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief EEBUS Data Choice Interface
 */
extern const EebusDataInterface eebus_data_choice_methods;

/**
 * @brief EEBUS Data Choice type check
 */
#define EEBUS_DATA_IS_CHOICE(cfg) (EEBUS_DATA_INTERFACE(cfg) == &eebus_data_choice_methods)

/**
 * @brief EEBUS Data Choice configuration, contines pointer to data that can vary and
 * type identifier.
 * A "Choice" itself means data can be any of several options, the entry Json text can be any of:
 * {
 *   "choiceA": [
 *     {"dataA" : 1}
 *   ]
 * }
 *
 * or
 *
 * {
 *   "choiceB": [
 *     {"dataB" : "Saple text"}
 *   ]
 * }
 *
 * @param struct_name Structure name associated with Json record
 * @param struct_field Structure field name.
 * Type of structure field shall be EebusJsonChoice
 * @param ce_cfg Choice Element configuration entry point
 */
#define EEBUS_DATA_CHOICE(struct_name, struct_field, ce_cfg)                       \
  {                                                                                \
      .interface_     = &eebus_data_choice_methods,                                \
      .name           = "",                                                        \
      .offset         = STRUCT_MEMBER_OFFSET(struct_name, struct_field),           \
      .type_id_offset = STRUCT_MEMBER_OFFSET(struct_name, struct_field##_type_id), \
      .metadata       = ce_cfg,                                                    \
  }

/**
 * @brief An element of Data Choiceconfiguration
 * @param ed_type EEBUS Data Configuration type name (tag, sequence, list, etc.)
 * @param ed_name Expected Data record name
 * @param struct_name Structure name associated with Data Choice element
 * @param ce_cfg Choice Element Data configuration entry point
 */
#define EEBUS_DATA_CHOICE_ELEMENT(ed_type, ed_name, struct_name, ce_cfg) \
  {                                                                      \
      .interface_ = &eebus_data_##ed_type##_methods,                     \
      .name       = ed_name,                                             \
      .offset     = 0,                                                   \
      .size       = sizeof(struct_name),                                 \
      .metadata   = ce_cfg,                                              \
  }

/**
 * @brief An empty element of EEBUS Data Choice
 * @param ed_name Expected Data record name
 */
#define EEBUS_DATA_CHOICE_ELEMENT_EMPTY(ed_name) EEBUS_DATA_STUB(ed_name)

/**
 * @brief The end of a Data Choice configuration that does not have all the elements
 *
 * The type id of an element of a Data Choice is its position in the table, which is a problem for a table that is
 * smaller because the elements that are not used are left out. With this end record, the table is followed by a list
 * of type ids instead: the type id of the element at position i is type_ids[i]. A type id that is not in the list is
 * a function that is not supported and is treated as an empty element (see EebusDataChoiceGetElement()).
 * @param type_ids Array of uint8_t, one type id for each element of the table
 */
#define EEBUS_DATA_CHOICE_END(type_ids) \
  {                                     \
      .name     = NULL,                 \
      .metadata = (type_ids),           \
  }

/**
 * @brief Gets the element of a Data Choice configuration with a type id
 * @param choice_cfg Data Choice configuration, an array that ends with EEBUS_DATA_END or EEBUS_DATA_CHOICE_END()
 * @param type_id Type id of the element
 * @return The element. NULL if the type id is not valid for the table. If the table ends with
 *         EEBUS_DATA_CHOICE_END(), a stub element for a type id that is not in its list.
 */
const EebusDataCfg* EebusDataChoiceGetElement(const EebusDataCfg* choice_cfg, int32_t type_id);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // SRC_COMMON_EEBUS_DATA_EEBUS_DATA_CHOICE_H_
