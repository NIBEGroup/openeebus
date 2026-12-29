cmake_minimum_required(VERSION 3.15)

# OpenEEBUS for FreeRTOS, lwIP and mbedTLS: the library with the LWIP backends for the SHIP transport and mDNS, the
# lwIP socket layer and the platform hooks of the example, and a small LPC and MPC heat pump on top (app/eebus_app.h).
#
# The project that includes this file provides the targets freertos_kernel, lwip, mbedtls, mbedcrypto and mbedx509.
# lwIP and mbedTLS have to be built with the options of config/, see README.md.

set(OPTION_WEBSOCKET_BACKEND "NATIVE_WEBSOCKETS" CACHE STRING
    "SHIP transport: NATIVE_WEBSOCKETS is the implementation on a socket layer and a TLS interface (lwIP and mbedTLS here), LIBWEBSOCKETS needs libwebsockets"
)
set_property(CACHE OPTION_WEBSOCKET_BACKEND PROPERTY STRINGS NATIVE_WEBSOCKETS LIBWEBSOCKETS)

set(OPTION_FREERTOS_MDNS_BACKEND "LWIP" CACHE STRING
    "mDNS for FreeRTOS targets: LWIP uses the responder of lwIP, FREERTOS the responder of this library"
)
set_property(CACHE OPTION_FREERTOS_MDNS_BACKEND PROPERTY STRINGS LWIP FREERTOS)

option(OPTION_SPINE_MODEL_LPC_MPC_ONLY
    "Keep only what the LPC and MPC use cases need in the SPINE model tables. It saves about 64 KB of ROM, \
the other use cases do not work then."
    ON
)

option(OPTION_FREERTOS_HEAP_WRAP
    "Serve malloc, calloc, realloc and free of the C library from the FreeRTOS heap (port/freertos_heap.c), so that lwIP, \
mbedTLS and the library share one memory pool. Needs a 32-bit target and heap_4 or heap_5. Switch it off if your \
project does that already, or hooks the allocators of lwIP and mbedTLS one by one."
    ON
)

set(OPTION_EXAMPLE_CONFIG_DIR "${CMAKE_CURRENT_LIST_DIR}/config" CACHE PATH
    "Directory with the lwipopts.h and the mbedtls_user_config.h that lwIP and mbedTLS are built with"
)

get_filename_component(OPENEEBUS_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(FREERTOS TRUE)
include(${OPENEEBUS_DIR}/sources.cmake)

# sources.cmake mixes relative entries with absolute ones, so only the relative ones get the directory of the library
foreach(LIST_NAME SOURCES HEADERS)
    set(ABSOLUTE_LIST "")
    foreach(ENTRY ${${LIST_NAME}})
        if(IS_ABSOLUTE ${ENTRY})
            list(APPEND ABSOLUTE_LIST ${ENTRY})
        else()
            list(APPEND ABSOLUTE_LIST ${OPENEEBUS_DIR}/${ENTRY})
        endif()
    endforeach()
    set(${LIST_NAME} ${ABSOLUTE_LIST})
endforeach()

add_library(openeebus_freertos_lwip)

target_sources(openeebus_freertos_lwip
    PRIVATE
    ${SOURCES}
    ${CMAKE_CURRENT_LIST_DIR}/app/eebus_app.c
    ${CMAKE_CURRENT_LIST_DIR}/app/cs_lpc_approver.c
    ${CMAKE_CURRENT_LIST_DIR}/app/cs_lpc_listener.c
    ${CMAKE_CURRENT_LIST_DIR}/app/mu_mpc_listener.c
    ${CMAKE_CURRENT_LIST_DIR}/port/platform_entropy.c
    ${CMAKE_CURRENT_LIST_DIR}/port/lwip_thread_sem.c
)

target_include_directories(openeebus_freertos_lwip
    PUBLIC
    ${OPENEEBUS_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/app
    PRIVATE
    # The application files include platform_entropy.h from port/
    ${CMAKE_CURRENT_LIST_DIR}/port
    ${OPTION_EXAMPLE_CONFIG_DIR}
)

target_compile_definitions(openeebus_freertos_lwip
    PRIVATE
    __freertos__
    # Without it the sources see the default mbedtls_config.h, whose structure layouts and options differ from those of
    # the mbedTLS library
    MBEDTLS_CONFIG_FILE="mbedtls_user_config.h"
    # The threads of the library free the per-thread netconn semaphore of lwIP (LWIP_NETCONN_SEM_PER_THREAD, see
    # config/lwipopts.h) when they end. Without this every connection that ends leaks one semaphore
    EEBUS_FREERTOS_LWIP_THREAD_SEM
    # Stack sizes in bytes of the library threads. The values are the library defaults, which are generous. Measure the
    # stack use on your target (MCU, compiler, TLS configuration) and set your own, for example with 20% free and at
    # least 384 bytes. With configCHECK_FOR_STACK_OVERFLOW 2 FreeRTOS fills new stacks with 0xa5, so the untouched
    # bytes can be counted after a test run.
    # EEBUS_SHIP_NODE_STACK_SIZE=4096
    # EEBUS_SHIP_CONNECTION_STACK_SIZE=4096
    # EEBUS_DEVICE_LOCAL_STACK_SIZE=10240
    # EEBUS_MDNS_BROWSE_STACK_SIZE=8192
    # EEBUS_NATIVE_WS_CLIENT_STACK_SIZE=4096
    # EEBUS_NATIVE_WS_SERVER_STACK_SIZE=4096
    # EEBUS_NATIVE_HTTP_ACCEPT_STACK_SIZE=3072
)

if(OPTION_SPINE_MODEL_LPC_MPC_ONLY)
    target_compile_definitions(openeebus_freertos_lwip PRIVATE EEBUS_SPINE_MODEL_LPC_MPC_ONLY)
endif()

target_compile_options(openeebus_freertos_lwip
    PRIVATE
    -Wno-unused-parameter
    -Wno-missing-field-initializers
)

target_link_libraries(openeebus_freertos_lwip
    PRIVATE
    freertos_kernel
    lwip
    mbedtls
    mbedcrypto
    mbedx509
)

# One memory pool. The wrapped symbols are replaced at the final link, so the flags and the object are given to the
# target that links this library. The object is added to that link directly and not through this static library, where
# the order of the libraries on the link line could leave the __wrap_ functions unresolved for lwIP and mbedTLS.
if(OPTION_FREERTOS_HEAP_WRAP)
    add_library(openeebus_freertos_heap OBJECT ${CMAKE_CURRENT_LIST_DIR}/port/freertos_heap.c)
    target_link_libraries(openeebus_freertos_heap PRIVATE freertos_kernel)

    target_link_libraries(openeebus_freertos_lwip INTERFACE $<TARGET_OBJECTS:openeebus_freertos_heap>)
    target_link_options(openeebus_freertos_lwip INTERFACE
        -Wl,--wrap=malloc
        -Wl,--wrap=calloc
        -Wl,--wrap=realloc
        -Wl,--wrap=free
        -Wl,--wrap=_malloc_r
        -Wl,--wrap=_calloc_r
        -Wl,--wrap=_realloc_r
        -Wl,--wrap=_free_r
    )
endif()
