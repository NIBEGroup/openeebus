cmake_minimum_required(VERSION 3.15)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/cli/eebus_cli_raw
    ${EXECUTABLE_OUTPUT_PATH}/cli/eebus_cli_raw)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/cli/eebus_cli_remote
    ${EXECUTABLE_OUTPUT_PATH}/cli/eebus_cli_remote)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/examples/demo_options
    ${EXECUTABLE_OUTPUT_PATH}/examples/demo_options)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/common/entity_address_list
    ${EXECUTABLE_OUTPUT_PATH}/common/entity_address_list)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/common/eebus_data
    ${EXECUTABLE_OUTPUT_PATH}/common/eebus_data)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/common/eebus_date_time
    ${EXECUTABLE_OUTPUT_PATH}/common/eebus_date_time)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/common/eebus_queue
    ${EXECUTABLE_OUTPUT_PATH}/common/eebus_queue)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/common/eebus_timer
    ${EXECUTABLE_OUTPUT_PATH}/common/eebus_timer)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/common/string_lut
    ${EXECUTABLE_OUTPUT_PATH}/common/string_lut)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/common/string_util
    ${EXECUTABLE_OUTPUT_PATH}/common/string_util)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/common/service_details
    ${EXECUTABLE_OUTPUT_PATH}/common/service_details)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/ship_connection/ship_connection
    ${EXECUTABLE_OUTPUT_PATH}/ship/ship_connection/ship_connection)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/service/service/eebus_service_config
    ${EXECUTABLE_OUTPUT_PATH}/service/service/eebus_service_config)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/service/service/eebus_service
   ${EXECUTABLE_OUTPUT_PATH}/service/eebus_service)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/mdns_entry
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/mdns_entry)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/ship_mdns
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/ship_mdns)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/mdns_dns/mdns_dns_response
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/mdns_dns/mdns_dns_response)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/mdns_dns/mdns_dns_name
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/mdns_dns/mdns_dns_name)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/mdns_dns/mdns_dns_query
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/mdns_dns/mdns_dns_query)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/mdns_dns/mdns_dns_question
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/mdns_dns/mdns_dns_question)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/mdns_dns/mdns_dns_record_iterator
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/mdns_dns/mdns_dns_record_iterator)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/mdns_dns/mdns_dns_service
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/mdns_dns/mdns_dns_service)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/mdns/mdns_dns/mdns_dns_service_container
    ${EXECUTABLE_OUTPUT_PATH}/ship/mdns/mdns_dns/mdns_dns_service_container)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/websocket/websocket_native
    ${EXECUTABLE_OUTPUT_PATH}/ship/websocket/websocket_native)

# Needs only the libwebsockets headers; skipped where they are not available
if(DEFINED LIBWEBSOCKETS_TARGET)
  set(LWS_TEST_INCLUDE_DIRS $<TARGET_PROPERTY:${LIBWEBSOCKETS_TARGET},INTERFACE_INCLUDE_DIRECTORIES>)
else()
  find_path(LWS_TEST_INCLUDE_DIRS libwebsockets.h)
endif()

if(LWS_TEST_INCLUDE_DIRS)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/websocket/websocket_lws
      ${EXECUTABLE_OUTPUT_PATH}/ship/websocket/websocket_lws)
endif()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/tls_certificate
    ${EXECUTABLE_OUTPUT_PATH}/ship/tls_certificate)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/ship_pairing
    ${EXECUTABLE_OUTPUT_PATH}/ship/ship_pairing)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/model/ship_message
    ${EXECUTABLE_OUTPUT_PATH}/ship/model/ship_message)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/ship_connection/ship_message_serialize
    ${EXECUTABLE_OUTPUT_PATH}/ship/ship_connection/ship_message_serialize)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/ship_connection/ship_message_deserialize
    ${EXECUTABLE_OUTPUT_PATH}/ship/ship_connection/ship_message_deserialize)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/model/datagram_header
    ${EXECUTABLE_OUTPUT_PATH}/spine/model/datagram_header)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/model/entity_types
    ${EXECUTABLE_OUTPUT_PATH}/spine/model/entity_types)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/model/feature_types
    ${EXECUTABLE_OUTPUT_PATH}/spine/model/feature_types)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/model/datagram_payload
    ${EXECUTABLE_OUTPUT_PATH}/spine/model/datagram_payload)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/model/node_management_discovery
    ${EXECUTABLE_OUTPUT_PATH}/spine/model/node_management_discovery)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/model/function_data
    ${EXECUTABLE_OUTPUT_PATH}/spine/model/function_data)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/feature
    ${EXECUTABLE_OUTPUT_PATH}/spine/feature)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/events
    ${EXECUTABLE_OUTPUT_PATH}/spine/events)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/binding
    ${EXECUTABLE_OUTPUT_PATH}/spine/binding)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/subscription
    ${EXECUTABLE_OUTPUT_PATH}/spine/subscription)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/function
    ${EXECUTABLE_OUTPUT_PATH}/spine/function)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/node_management/node_management_detailed_discovery
    ${EXECUTABLE_OUTPUT_PATH}/spine/node_management/node_management_detailed_discovery)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/node_management/node_management_remote
    ${EXECUTABLE_OUTPUT_PATH}/spine/node_management/node_management_remote)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/node_management/node_management_request
    ${EXECUTABLE_OUTPUT_PATH}/spine/node_management/node_management_request)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/device/sender
    ${EXECUTABLE_OUTPUT_PATH}/spine/device/sender)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/device/device_local
    ${EXECUTABLE_OUTPUT_PATH}/spine/device/device_local)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/spine/device/device_remote
    ${EXECUTABLE_OUTPUT_PATH}/spine/device/device_remote)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/ship_node/node_connection
    ${EXECUTABLE_OUTPUT_PATH}/ship/ship_node/node_connection)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/ship_node/node_connection_container
    ${EXECUTABLE_OUTPUT_PATH}/ship/ship_node/node_connection_container)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/ship_node/peer_recognition
    ${EXECUTABLE_OUTPUT_PATH}/ship/ship_node/peer_recognition)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/ship/ship_node/peer_removal
    ${EXECUTABLE_OUTPUT_PATH}/ship/ship_node/peer_removal)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/cs/lpc
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/cs/lpc)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/cs/lpc_lpp
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/cs/lpc_lpp)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/cem/ohpcf
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/cem/ohpcf)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/cem/ohpcf/two_remote
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/cem/ohpcf/two_remote)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/compressor/ohpcf
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/compressor/ohpcf)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/cs/lpp
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/cs/lpp)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/eg/lpc
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/eg/lpc)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/eg/lpc/two_remote
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/eg/lpc/two_remote)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/eg/lpp
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/eg/lpp)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/gcp/mgcp
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/gcp/mgcp)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/ma/mgcp
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/ma/mgcp)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/ma/mpc
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/ma/mpc)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/ma/two_remote
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/ma/two_remote)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/actor/mu/mpc
    ${EXECUTABLE_OUTPUT_PATH}/use_case/actor/mu/mpc)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/model/ohpcf_types
    ${EXECUTABLE_OUTPUT_PATH}/use_case/model/ohpcf_types)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/model/scaled_value
    ${EXECUTABLE_OUTPUT_PATH}/use_case/model/scaled_value)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/use_case/specialization/helper
    ${EXECUTABLE_OUTPUT_PATH}/use_case/specialization/helper)
