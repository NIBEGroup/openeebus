# SHIP WebSocket/HTTP transport backend selection.
#
# LIBWEBSOCKETS (default) is this library's original implementation -
# lws/websocket.c, lws/websocket_client.c, lws/websocket_server.c, lws/http_server.c and the
# lws/*_creator.c files talk to libwebsockets (lws_*) directly.
#
# NATIVE_WEBSOCKETS is an alternative implementation of the same
# WebsocketInterface/WebsocketCreatorInterface/HttpServerInterface contracts,
# hand-rolling the RFC 6455 handshake/framing directly on an EebusSocketObject and
# a TLS interface instead of depending on libwebsockets. OPTION_NATIVE_SOCKET chooses the sockets (LWIP, POSIX or
# WINSOCK, or EXTERNAL when the application defines EebusSocketCreateConnection() and EebusSocketCreateListener()
# itself) and OPTION_NATIVE_TLS the TLS library (MBEDTLS or OPENSSL). Their defaults depend on the build: LWIP and
# MBEDTLS for a FreeRTOS integration (FREERTOS is set), WINSOCK and OPENSSL on Windows and POSIX and OPENSSL
# elsewhere. With mbedTLS it requires the application to give it the random number generator (TlsMbedtlsRngInit()).
if(NOT DEFINED OPTION_WEBSOCKET_BACKEND)
  set(OPTION_WEBSOCKET_BACKEND "LIBWEBSOCKETS")
endif()

if(OPTION_WEBSOCKET_BACKEND STREQUAL "NATIVE_WEBSOCKETS")
  # The sockets and the TLS library of the NATIVE_WEBSOCKETS backend: LWIP, POSIX or WINSOCK sockets (or EXTERNAL), mbedTLS or
  # OpenSSL. The defaults are those of the build: a FreeRTOS integration runs on lwIP and mbedTLS, whose include
  # directories and libraries it provides, while the desktop project builds against the sockets of the system and
  # OpenSSL.
  if(FREERTOS)
    set(EEBUS_NATIVE_SOCKET_DEFAULT "LWIP")
    set(EEBUS_NATIVE_TLS_DEFAULT "MBEDTLS")
  elseif(WIN32)
    set(EEBUS_NATIVE_SOCKET_DEFAULT "WINSOCK")
    set(EEBUS_NATIVE_TLS_DEFAULT "OPENSSL")
  else()
    set(EEBUS_NATIVE_SOCKET_DEFAULT "POSIX")
    set(EEBUS_NATIVE_TLS_DEFAULT "OPENSSL")
  endif()

  if(NOT DEFINED OPTION_NATIVE_SOCKET)
    set(OPTION_NATIVE_SOCKET ${EEBUS_NATIVE_SOCKET_DEFAULT})
  endif()

  if(NOT DEFINED OPTION_NATIVE_TLS)
    set(OPTION_NATIVE_TLS ${EEBUS_NATIVE_TLS_DEFAULT})
  endif()

  set(EEBUS_WEBSOCKET_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/websocket_write_queue.c
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_native.c
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_client_native.c
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_client_creator_native.c
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_server_creator_native.c
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_server_native.c
    ${CMAKE_CURRENT_LIST_DIR}/native/http_server_native.c
    ${CMAKE_CURRENT_LIST_DIR}/native/tls/tls_peer.c
  )
  set(EEBUS_WEBSOCKET_HEADERS
    ${CMAKE_CURRENT_LIST_DIR}/websocket.h
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_client_native.h
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_server_creator_native.h
    ${CMAKE_CURRENT_LIST_DIR}/websocket_write_queue.h
    ${CMAKE_CURRENT_LIST_DIR}/native/tls/tls.h
    ${CMAKE_CURRENT_LIST_DIR}/native/tls/tls_peer.h
    ${CMAKE_CURRENT_LIST_DIR}/../../common/eebus_socket/eebus_socket.h
    ${CMAKE_CURRENT_LIST_DIR}/../../common/eebus_socket/eebus_socket_interface.h
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_native.h
    ${CMAKE_CURRENT_LIST_DIR}/native/websocket_server_native.h
    ${CMAKE_CURRENT_LIST_DIR}/native/http_server_native.h
    ${CMAKE_CURRENT_LIST_DIR}/websocket_client_creator.h
    ${CMAKE_CURRENT_LIST_DIR}/http_server.h
  )

  if(OPTION_NATIVE_SOCKET STREQUAL "LWIP")
    list(APPEND EEBUS_WEBSOCKET_SOURCES ${CMAKE_CURRENT_LIST_DIR}/../../common/eebus_socket/eebus_socket_lwip.c)
  elseif(OPTION_NATIVE_SOCKET STREQUAL "POSIX")
    list(APPEND EEBUS_WEBSOCKET_SOURCES ${CMAKE_CURRENT_LIST_DIR}/../../common/eebus_socket/eebus_socket_posix.c)
  elseif(OPTION_NATIVE_SOCKET STREQUAL "WINSOCK")
    list(APPEND EEBUS_WEBSOCKET_SOURCES ${CMAKE_CURRENT_LIST_DIR}/../../common/eebus_socket/eebus_socket_winsock.c)
  elseif(NOT OPTION_NATIVE_SOCKET STREQUAL "EXTERNAL")
    message(FATAL_ERROR "Unknown OPTION_NATIVE_SOCKET '${OPTION_NATIVE_SOCKET}' (expected LWIP, POSIX, WINSOCK or EXTERNAL)")
  endif()

  if(OPTION_NATIVE_TLS STREQUAL "MBEDTLS")
    list(APPEND EEBUS_WEBSOCKET_SOURCES
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_mbedtls.c
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_mbedtls_v3.c
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_mbedtls_v4.c
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_rng_mbedtls.c
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_rng_mbedtls_v3.c
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_rng_mbedtls_v4.c
    )
    list(APPEND EEBUS_WEBSOCKET_HEADERS
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_mbedtls_version.h
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_rng_interface.h
      ${CMAKE_CURRENT_LIST_DIR}/native/tls/mbedtls/tls_rng_mbedtls.h
    )
  elseif(OPTION_NATIVE_TLS STREQUAL "OPENSSL")
    list(APPEND EEBUS_WEBSOCKET_SOURCES ${CMAKE_CURRENT_LIST_DIR}/native/tls/openssl/tls_openssl.c)
  else()
    message(FATAL_ERROR "Unknown OPTION_NATIVE_TLS '${OPTION_NATIVE_TLS}' (expected MBEDTLS or OPENSSL)")
  endif()
elseif(OPTION_WEBSOCKET_BACKEND STREQUAL "LIBWEBSOCKETS")
  set(EEBUS_WEBSOCKET_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/websocket_write_queue.c
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket.c
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_client_creator.c
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_server_creator.c
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_client.c
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_server.c
    ${CMAKE_CURRENT_LIST_DIR}/lws/http_server.c
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_debug.c
  )
  set(EEBUS_WEBSOCKET_HEADERS
    ${CMAKE_CURRENT_LIST_DIR}/websocket_write_queue.h
    ${CMAKE_CURRENT_LIST_DIR}/websocket.h
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_client.h
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_internal.h
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_server.h
    ${CMAKE_CURRENT_LIST_DIR}/http_server.h
    ${CMAKE_CURRENT_LIST_DIR}/websocket_client_creator.h
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_server_creator.h
    ${CMAKE_CURRENT_LIST_DIR}/lws/websocket_debug.h
  )
else()
  message(FATAL_ERROR
    "Unknown OPTION_WEBSOCKET_BACKEND '${OPTION_WEBSOCKET_BACKEND}' (expected LIBWEBSOCKETS or NATIVE_WEBSOCKETS)"
  )
endif()
