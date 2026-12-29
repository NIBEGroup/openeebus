cmake_minimum_required(VERSION 3.15)

set(TEST_NAME websocket_lws_test)

project(${TESTS_NAME} LANGUAGES C CXX)

add_executable(${TEST_NAME})

# Set proper runtime library for Windows to avoid LIBCMT conflicts
if(WIN32)
  set_property(TARGET ${TEST_NAME} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()

target_sources(
  ${TEST_NAME}
  PRIVATE
  ${GTEST_SOURCES}

  # Main project sources
  ${MAIN_PROJ_SOURCES_PATH}/common/eebus_mutex/eebus_mutex.c
  ${MAIN_PROJ_SOURCES_PATH}/common/eebus_queue/eebus_queue.c
  ${MAIN_PROJ_SOURCES_PATH}/common/eebus_thread/eebus_thread.c
  ${MAIN_PROJ_SOURCES_PATH}/common/string_util.c
  ${MAIN_PROJ_SOURCES_PATH}/ship/websocket/lws/websocket.c
  ${MAIN_PROJ_SOURCES_PATH}/ship/websocket/lws/websocket_client.c
  ${MAIN_PROJ_SOURCES_PATH}/ship/websocket/lws/websocket_debug.c
  ${MAIN_PROJ_SOURCES_PATH}/ship/websocket/websocket_write_queue.c

  ${MOCKS_SOURCES_PATH}/ship/tls_certificate/tls_certificate_mock.cpp

  lws_stub.c
  tls_certificate_stub.c
  websocket_lws_test.cpp
)

target_include_directories(
  ${TEST_NAME}
  PRIVATE
  ${PROJECT_INCLUDES_PATH}
)

target_compile_options(
  ${TEST_NAME}
  PRIVATE
  ${PROJECT_COMPILE_OPTIONS}
)

# Only the libwebsockets headers are needed: its functions used by the code are replaced by test stubs.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  # The directory is searched last, so that it can not hide the GoogleTest headers when both are installed in the same
  # place. Ordering within target_include_directories() is not enough: it does not reach the headers of the linked
  # GoogleTest target.
  target_compile_options(${TEST_NAME} PRIVATE "SHELL:-idirafter $<JOIN:${LWS_TEST_INCLUDE_DIRS}, -idirafter >")
else()
  target_include_directories(
    ${TEST_NAME}
    SYSTEM AFTER
    PRIVATE
    ${LWS_TEST_INCLUDE_DIRS}
  )
endif()

target_compile_definitions(
  ${TEST_NAME}
  PRIVATE
  ${PROJECT_COMPILE_DEFINITIONS}
  MEMORY_LEAKS_TEST
)

target_link_options(
  ${TEST_NAME}
  PRIVATE
  ${PROJECT_LINK_OPTIONS}
)

target_link_libraries(
  ${TEST_NAME}
  PRIVATE
  ${PROJECT_LINK_LIBRARIES}
)

add_test(
  NAME
  ${TEST_NAME}
  COMMAND
  ${EXECUTABLE_OUTPUT_PATH}/${TEST_NAME}
)

gtest_discover_tests(${TEST_NAME})
