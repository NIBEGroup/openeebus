# EEBUS library main CMake file

cmake_minimum_required (VERSION 3.15)

set(PROJECT_NAME "openeebus")

# Set consistent runtime library for all targets on Windows BEFORE project()
if(WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()

include(ProcessorCount)
ProcessorCount(PROCESSORS_NUM)

set(CMAKE_ECLIPSE_MAKE_ARGUMENTS ${CMAKE_ECLIPSE_MAKE_ARGUMENTS} "--no-print-directory -j${PROCESSORS_NUM} -r -s" CACHE STRING "Make parameters")

project(${PROJECT_NAME} LANGUAGES C)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OPTION_ASAN "Enable AddressSanitizer" OFF)
option(OPTION_MDNS_USE_AVAHI_CLIENT "Enable mDNS avahi-client implementation" OFF)
option(OPTION_OPENEEBUS_TESTS "Enable openeebus tests to be built with the project" OFF)
option(OPTION_INTEGRATION_TESTS "Enable pytest-based integration tests" OFF)

# Size of the buffer for one command line of the CLI (EEBUS_CLI_BUFFER_SIZE, see src/cli/eebus_cli.h). The integration
# tests send whole datagrams through the CLI, which need more room than the default.
if(OPTION_INTEGRATION_TESTS)
  set(CLI_BUFFER_SIZE_DEFAULT 2048)
else()
  set(CLI_BUFFER_SIZE_DEFAULT 200)
endif()
set(OPTION_CLI_BUFFER_SIZE ${CLI_BUFFER_SIZE_DEFAULT} CACHE STRING "Size of the buffer for one command line of the CLI")

# SHIP WebSocket/HTTP transport backend: LIBWEBSOCKETS (default) or NATIVE_WEBSOCKETS.
# Its default lives in src/ship/websocket/websocket_sources.cmake (included
# below via sources.cmake); the check here only needs to know, before that
# point, whether to skip finding libwebsockets - `-DOPTION_WEBSOCKET_BACKEND=`
# on the command line is already visible via DEFINED at this point either way.

set(PROJECT_COMPILE_OPTIONS "")

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    list(APPEND PROJECT_COMPILE_OPTIONS -Wall -Wextra -Werror)

    if(OPTION_ASAN)
        message(STATUS "AddressSanitizer enabled")
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fsanitize=address -fno-omit-frame-pointer -g3")
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fsanitize=address -fno-omit-frame-pointer")
        set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -fsanitize=address -fno-omit-frame-pointer")
    endif()
elseif(OPTION_ASAN)
    message(WARNING "AddressSanitizer is only supported with GCC and Clang compilers.")
endif()

# TODO: Change STATIC to SHARED when libeebus is a part of SDK
add_library(${PROJECT_NAME} STATIC)

if(WIN32)
    # Set vcpkg installation paths
    set(VCPKG_ROOT $ENV{VCPKG_ROOT})
    set(VCPKG_INSTALLED "${VCPKG_ROOT}/installed/x64-windows")
    message(STATUS "Using vcpkg installed libraries from: ${VCPKG_INSTALLED}")

    # Add vcpkg to CMAKE_PREFIX_PATH so find_package can locate packages
    list(APPEND CMAKE_PREFIX_PATH "${VCPKG_INSTALLED}")

    # Set proper runtime library for Windows to avoid LIBCMT conflicts
    set_property(TARGET ${PROJECT_NAME} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

    # Add Bonjour SDK paths for Windows
    set(BONJOUR_SDK_HOME $ENV{BONJOUR_SDK_HOME})
    set(BONJOUR_LIB_PATH "${BONJOUR_SDK_HOME}/Lib/x64/dnssd.lib")
    if(EXISTS "${BONJOUR_SDK_HOME}" AND EXISTS "${BONJOUR_LIB_PATH}")
        target_include_directories(${PROJECT_NAME} PRIVATE "${BONJOUR_SDK_HOME}/Include")
        target_link_directories(${PROJECT_NAME} PUBLIC "${BONJOUR_SDK_HOME}/Lib/x64")
        message(STATUS "Found Bonjour SDK at: ${BONJOUR_SDK_HOME}")
        set(BONJOUR_FOUND TRUE)
    else()
        # Try vcpkg-installed mdnsresponder as fallback
        find_library(DNSSD_LIBRARY
            NAMES dnssd
            PATHS "${VCPKG_INSTALLED}/lib"
            NO_DEFAULT_PATH)
        find_path(DNSSD_INCLUDE_DIR
            NAMES dns_sd.h
            PATHS "${VCPKG_INSTALLED}/include"
            NO_DEFAULT_PATH)
        if(DNSSD_LIBRARY AND DNSSD_INCLUDE_DIR)
            target_include_directories(${PROJECT_NAME} PRIVATE "${DNSSD_INCLUDE_DIR}")
            target_link_directories(${PROJECT_NAME} PUBLIC "${VCPKG_INSTALLED}/lib")
            message(STATUS "Found dnssd via vcpkg: ${DNSSD_LIBRARY}")
            set(BONJOUR_FOUND TRUE)
        else()
            message(WARNING "Bonjour SDK not found at: ${BONJOUR_SDK_HOME}")
            message(FATAL_ERROR "Please install Bonjour SDK or mdnsresponder via vcpkg")
            set(BONJOUR_FOUND FALSE)
        endif()
    endif()

    # Try to find pthreads via vcpkg with more specific library names
    find_library(PTHREAD_LIBRARY
        NAMES pthreadVCE32 pthreadVCE3 pthreadVCE3 pthread
        PATHS "${VCPKG_INSTALLED}/lib" "${VCPKG_INSTALLED}/debug/lib"
        NO_DEFAULT_PATH)

    find_path(PTHREAD_INCLUDE_DIR
        NAMES pthread.h
        PATHS "${VCPKG_INSTALLED}/include"
        NO_DEFAULT_PATH)

    if(PTHREAD_LIBRARY AND PTHREAD_INCLUDE_DIR)
        message(STATUS "Found pthread library: ${PTHREAD_LIBRARY}")
        message(STATUS "Found pthread include: ${PTHREAD_INCLUDE_DIR}")
        add_library(pthread_imported STATIC IMPORTED)
        set_target_properties(pthread_imported PROPERTIES IMPORTED_LOCATION "${PTHREAD_LIBRARY}")
        target_include_directories(pthread_imported INTERFACE "${PTHREAD_INCLUDE_DIR}")
        set(THREAD_LIBRARY pthread_imported)
    else()
        message(ERROR "Could not find pthread library!")
    endif()
endif()

# Find dependencies - use pkg-config on Linux/macOS, find_package on Windows (vcpkg). The PkgConfig package is only
# looked for where pkg_check_modules() is called: for libwebsockets and for the Avahi client library.

# libwebsockets Library - only needed for the LIBWEBSOCKETS SHIP transport
# backend (see src/ship/websocket/websocket_sources.cmake, included via
# sources.cmake below, for OPTION_WEBSOCKET_BACKEND). The NATIVE_WEBSOCKETS backend talks
# to lwIP/mbedTLS directly and needs no third-party networking library here.
if(NOT DEFINED OPTION_WEBSOCKET_BACKEND OR OPTION_WEBSOCKET_BACKEND STREQUAL "LIBWEBSOCKETS")
  if(WIN32)
    find_package(libwebsockets CONFIG REQUIRED)
    # Pick the correct libwebsockets target depending on how it was built
    if(TARGET websockets_shared)
      set(LIBWEBSOCKETS_TARGET websockets_shared)
    elseif(TARGET websockets)
      set(LIBWEBSOCKETS_TARGET websockets)
    elseif(TARGET libwebsockets::websockets_shared)
      set(LIBWEBSOCKETS_TARGET libwebsockets::websockets_shared)
    elseif(TARGET libwebsockets::websockets)
      set(LIBWEBSOCKETS_TARGET libwebsockets::websockets)
    else()
      message(FATAL_ERROR "libwebsockets found, but no known CMake target exists (websockets/websockets_shared).")
    endif()
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBWEBSOCKETS REQUIRED IMPORTED_TARGET libwebsockets)
    set(LIBWEBSOCKETS_TARGET PkgConfig::LIBWEBSOCKETS)
  endif()
endif()

find_package(OpenSSL REQUIRED)
if (APPLE)
  set(OPEN_SSL_LIBRARIES ${OPEN_SSL_LIBRARIES} OpenSSL::Crypto)
elseif(WIN32)
  # For Windows, we need to link both SSL and Crypto libraries
  # to ensure all OpenSSL functionality is available
  set(OPEN_SSL_LIBRARIES ${OPEN_SSL_LIBRARIES} OpenSSL::SSL)
  set(OPEN_SSL_LIBRARIES ${OPEN_SSL_LIBRARIES} OpenSSL::Crypto)
else()
  set(OPEN_SSL_LIBRARIES ${OPEN_SSL_LIBRARIES} crypto)
endif()

set(EXECUTABLE_OUTPUT_PATH ${PROJECT_BINARY_DIR})

message(STATUS "TARGET_COMPILE_OPTIONS    " ${TARGET_COMPILE_OPTIONS})
message(STATUS "TARGET_DEFINITION_OPTIONS " ${TARGET_DEFINITION_OPTIONS})
message(STATUS "TARGET_LINK_OPTIONS       " ${TARGET_LINK_OPTIONS})

include(sources.cmake)

target_sources(
  ${PROJECT_NAME}
  PRIVATE
    ${SOURCES}
    ${HEADERS}
)

if(OPTION_WEBSOCKET_BACKEND STREQUAL "NATIVE_WEBSOCKETS")
  # The application can tell which sockets the native backend was built with by these
  if(OPTION_NATIVE_SOCKET STREQUAL "POSIX")
    target_compile_definitions(${PROJECT_NAME} PUBLIC EEBUS_NATIVE_SOCKET_POSIX)
  elseif(OPTION_NATIVE_SOCKET STREQUAL "WINSOCK")
    target_compile_definitions(${PROJECT_NAME} PUBLIC EEBUS_NATIVE_SOCKET_WINSOCK)
    target_link_libraries(${PROJECT_NAME} PUBLIC ws2_32)
  endif()

  # The TLS code of OpenSSL is in libssl, which only libcrypto is linked for otherwise
  if(OPTION_NATIVE_TLS STREQUAL "OPENSSL")
    set(OPEN_SSL_LIBRARIES ${OPEN_SSL_LIBRARIES} OpenSSL::SSL)
  endif()
endif()

# Add Windows-specific applink.c to have the OPENSSL_Applink() available (required for OpenSSL on Windows)
if(WIN32)
  target_sources(
    ${PROJECT_NAME}
    PUBLIC
      src/ship/tls_certificate/applink.c
  )
endif()

# Public: the demos size the buffer of their command line with it
target_compile_definitions(
  ${PROJECT_NAME}
  PUBLIC
    EEBUS_CLI_BUFFER_SIZE=${OPTION_CLI_BUFFER_SIZE}
)

# The "raw" CLI command sends a datagram to a peer as it is. Only the integration tests need it.
# Its source file is added by sources.cmake, here only the definition that enables it is set.
if(OPTION_INTEGRATION_TESTS)
  target_compile_definitions(
    ${PROJECT_NAME}
    PRIVATE
      EEBUS_CLI_RAW
  )
endif()

set(OPENEEBUS_EXTRA_INCLUDES "" CACHE STRING "Additional include directories injected by the product")

target_include_directories(
  ${PROJECT_NAME}
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
  PRIVATE
    ${OPENEEBUS_EXTRA_INCLUDES}
)

target_compile_options(
  ${PROJECT_NAME}
  PRIVATE
    ${PROJECT_COMPILE_OPTIONS}
)

# Warn if there are unresolved symbols in libeebus.
# There should not be any unresolved symbols, and we don't want to
# wait until the executable is linked to find out.
if(WIN32)
  # Windows-specific linker options to avoid runtime library conflicts
  target_link_options(
    ${PROJECT_NAME}
    PRIVATE
      "/NODEFAULTLIB:LIBCMT"
  )
else()
  target_link_options(
    ${PROJECT_NAME}
    PRIVATE
      "-Wl,--no-undefined"
  )
endif()

# mDNS/DNS-SD Library
if(WIN32)
  # Windows uses Bonjour SDK (checked earlier in the file)
  set(DNS_SD_LIB "dnssd")
elseif(APPLE)
  # macOS has native mDNS support, no extra library needed
  set(DNS_SD_LIB "")
else()
  if (OPTION_MDNS_USE_AVAHI_CLIENT)
    # Linux uses Avahi client library
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(AVAHI REQUIRED IMPORTED_TARGET avahi-client)
    set(DNS_SD_LIB PkgConfig::AVAHI)
  else()
    # Linux uses libavahi-compat-libdnssd
    find_library(DNS_SD_LIBRARY NAMES dns_sd)
    if(NOT DNS_SD_LIBRARY)
      message(FATAL_ERROR "dns_sd library not found. Install libavahi-compat-libdnssd-dev (Debian/Ubuntu) or avahi-compat-libdns_sd-devel (Fedora/RHEL)")
    endif()
    set(DNS_SD_LIB ${DNS_SD_LIBRARY})
  endif()
endif()

target_link_libraries(
  ${PROJECT_NAME}
  PRIVATE
    ${THREAD_LIBRARY}
    ${LIBWEBSOCKETS_TARGET}
    ${LIBWEBSOCKETS_DEP_LIBS}
    ${DNS_SD_LIB}
    ${OPEN_SSL_LIBRARIES}
)

add_subdirectory(examples/heat_pump)
add_subdirectory(examples/hems)
add_subdirectory(examples/ev_charger)

if(OPTION_OPENEEBUS_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
