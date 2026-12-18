cmake_minimum_required(VERSION 3.15)

project(${TESTS_NAME} LANGUAGES C CXX)

# The same tests run on both implementations of tls_certificate.h: the OpenSSL one and the mbedTLS one
function(add_tls_certificate_test TEST_NAME TLS_CERTIFICATE_SOURCE)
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
    ${MAIN_PROJ_SOURCES_PATH}/common/string_util.c
    ${TLS_CERTIFICATE_SOURCE}

    tls_certificate_test.cpp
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

  add_test(
    NAME
    ${TEST_NAME}
    COMMAND
    ${EXECUTABLE_OUTPUT_PATH}/${TEST_NAME}
  )

  gtest_discover_tests(${TEST_NAME})
endfunction()

add_tls_certificate_test(tls_certificate_test ${MAIN_PROJ_SOURCES_PATH}/ship/tls_certificate/tls_certificate.c)
target_link_libraries(tls_certificate_test PRIVATE ${PROJECT_LINK_LIBRARIES} ${OPEN_SSL_LIBRARIES})

# mbedTLS (3.x with PSA) has to be installed for this one, it is skipped if it is not
find_package(MbedTLS CONFIG QUIET HINTS /opt/homebrew/opt/mbedtls /usr/local/opt/mbedtls)
if(MbedTLS_FOUND)
  add_tls_certificate_test(
    tls_certificate_mbedtls_test
    ${MAIN_PROJ_SOURCES_PATH}/ship/tls_certificate/tls_certificate_mbedtls.c
  )
  target_link_libraries(tls_certificate_mbedtls_test PRIVATE ${PROJECT_LINK_LIBRARIES} MbedTLS::mbedtls MbedTLS::mbedcrypto MbedTLS::mbedx509)
else()
  message(STATUS "mbedTLS not found, tls_certificate_mbedtls_test is not built")
endif()
