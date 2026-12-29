# Native WebSocket Backend

The SHIP transport of OpenEEBUS can run on one of two WebSocket implementations:

| `OPTION_WEBSOCKET_BACKEND` | What it is |
|---|---|
| `LIBWEBSOCKETS` (default) | Built on [libwebsockets](https://libwebsockets.org/), which has to be installed and built for the target. |
| `NATIVE_WEBSOCKETS` | A small implementation in `src/ship/websocket/native`. It does the HTTP upgrade and the RFC 6455 framing itself, on a socket object and a TLS object that the build selects. It needs no libwebsockets. |

Both implement the same interfaces (`WebsocketInterface`, `WebsocketCreatorInterface`, `HttpServerInterface`), so the
application code that uses the service (`EebusServiceCreate()`, the use cases, the listeners) does not change. The
default is `LIBWEBSOCKETS`, so an existing build is not affected until it selects `NATIVE_WEBSOCKETS`.

The native backend is not specific to one platform. The sockets and the TLS library are chosen when the library is
built, and the threads, mutexes and queues are the wrappers of `src/common` of the platform, so the same code is meant for:

| Platform | `OPTION_NATIVE_SOCKET` | `OPTION_NATIVE_TLS` |
|---|---|---|
| Linux, macOS | `POSIX` | `OPENSSL` |
| FreeRTOS with lwIP | `LWIP`, or `EXTERNAL` for the sockets of your firmware | `MBEDTLS` (3.6, and 4.x with [limits](#mbedtls-4x)) |
| Windows | `WINSOCK` | `OPENSSL` |

The table lists the combinations that the build is meant for, and a combination that is not in it is not one of them.
The native backend is the only choice where libwebsockets is
not available, such as a microcontroller, but it also removes that dependency from a desktop build: it needs OpenSSL
and nothing else for the WebSocket and the HTTP upgrade.

## How it works

- Each connection has **one thread** that reads frames and also writes what is queued by `Write()` and `Close()`. There
  is no event loop. The thread waits in `select()` with a short timeout, so that the SHIP and SPINE code can answer
  from inside a read callback without blocking the read.
- The server has one more thread that only accepts connections (`HttpAccept`). Each accepted connection gets its own
  thread for the TLS handshake and the upgrade.
- The accept thread sorts the errors of `socket_accept`. An accept that was interrupted or aborted by the peer
  (`EINTR`, `EAGAIN`, `ECONNABORTED`, `EPROTO`) is retried at once. Any other failure, such as running out of
  descriptors or memory, makes the thread wait 100 ms before it tries again, doubling the wait up to 1 s, and the wait
  starts over after a good accept. The wait is cut in slices of 100 ms, so closing the server is not delayed by it.
- Each thread has a stack of its own, and the library chooses its size where it creates the thread
  (`websocket_client_native.c`, `websocket_server_native.c` and `http_server_native.c`). Measure the use on your
  target, as it depends on the TLS library and its configuration.
- The TLS profile is the same as that of the libwebsockets backend: TLS 1.2 only, ECDHE with ECDSA certificates and the
  curve secp256r1. The peer is identified by the SKI of its certificate, not by a certificate chain.
- The TLS object reports the SKI and the SHA-256 fingerprint of the certificate of the peer to a callback in the middle
  of the handshake. SHIP pairing (see [ship_pairing.md](ship_pairing.md)) trusts a peer by that fingerprint, so both
  roles support it like the libwebsockets backend does:
  - A client that is given a fingerprint (`WebsocketClientCreatorCreateWithFingerprint()`) connects only if the
    certificate of the server has that fingerprint. The SKI is then not compared. Without a fingerprint it compares the
    SKI. A client that is given neither does not connect.
  - The server keeps the fingerprint with the connection and hands it to the SHIP layer through
    `HttpServerGetPeerFingerprint(server, ski)`, which looks up the connection by the SKI that the SHIP callback was
    given. The connection threads call the SHIP layer at the same time, so a single value of the server would be the
    fingerprint of whichever peer connected last. The libwebsockets backend serves its connections one after another and
    ignores the SKI.
- The TLS object is a decorator over the socket. `TlsConnect()` (`tls.h`) runs the handshake over a connected
  `EebusSocketObject` and returns another `EebusSocketObject` that reads and writes the decrypted data, so the
  WebSocket code uses a plain and a TLS connection in the same way. On success the TLS object owns the socket and
  closes it, on failure the caller keeps it. The SKI of the peer goes to a callback in the middle of the handshake, and
  a result other than 0 refuses the peer and aborts the handshake. No close notify is sent when the connection ends.
- Only IPv4 is supported, by all the socket backends of the library.

## Switching to it

Select the backend, the sockets and the TLS library when you configure the library:

| Variable | Values | Default |
|---|---|---|
| `OPTION_WEBSOCKET_BACKEND` | `LIBWEBSOCKETS`, `NATIVE_WEBSOCKETS` | `LIBWEBSOCKETS` |
| `OPTION_NATIVE_SOCKET` | `LWIP`, `POSIX`, `WINSOCK`, `EXTERNAL` | `LWIP` (`FREERTOS`), `WINSOCK` (Windows), else `POSIX` |
| `OPTION_NATIVE_TLS` | `MBEDTLS`, `OPENSSL` | `MBEDTLS` (`FREERTOS`), else `OPENSSL` |

The last two apply to `NATIVE_WEBSOCKETS` only. Their defaults follow the build: a FreeRTOS integration (it sets `FREERTOS`, see
[below](#freertos-lwip-and-mbedtls)) gets lwIP and mbedTLS, which it has to provide, and the desktop project gets the
sockets of the system and OpenSSL.

The socket choices are:

| `OPTION_NATIVE_SOCKET` | Sockets | Use for |
|---|---|---|
| `LWIP` | `eebus_socket_lwip.c`, lwIP sockets | A firmware on lwIP that is content with the assumptions listed [below](#what-the-lwip-sockets-of-the-library-assume) |
| `POSIX` | `eebus_socket_posix.c` | Linux and macOS |
| `WINSOCK` | `eebus_socket_winsock.c`, links `ws2_32` | Windows |
| `EXTERNAL` | none: your firmware defines the two functions | A firmware that has its own socket layer, see [below](#overriding-the-sockets) |

### Linux and macOS, with POSIX sockets and OpenSSL

```
cmake -S third_party/openeebus -B build_native -GNinja \
      -DOPTION_WEBSOCKET_BACKEND=NATIVE_WEBSOCKETS -DOPTION_NATIVE_SOCKET=POSIX -DOPTION_NATIVE_TLS=OPENSSL
cmake --build build_native --target hems
```

Nothing else changes: the OpenSSL backend needs no random number generator from the application, and libwebsockets
does not have to be installed.

### Windows, with Winsock and OpenSSL

```
cmake -S third_party/openeebus -B build_native -DOPTION_WEBSOCKET_BACKEND=NATIVE_WEBSOCKETS ^
      -DOPTION_NATIVE_SOCKET=WINSOCK -DOPTION_NATIVE_TLS=OPENSSL
```

The sockets link `ws2_32`, and OpenSSL comes from vcpkg as in [Building on Windows](build_windows.md). libwebsockets is
not needed. The mDNS part does not depend on the WebSocket backend, so the Bonjour SDK is still needed.

### FreeRTOS, lwIP and mbedTLS

Set `FREERTOS` before you include `sources.cmake` of the library, and select the backend:

```cmake
set(OPTION_WEBSOCKET_BACKEND NATIVE_WEBSOCKETS)
set(OPTION_NATIVE_SOCKET LWIP)               # or EXTERNAL, see below
set(OPTION_FREERTOS_MDNS_BACKEND LWIP)       # the mDNS responder of lwIP, independent of the WebSocket backend
set(FREERTOS TRUE)
include(third_party/openeebus/sources.cmake)
```

The application has to do one thing more than with libwebsockets: with mbedTLS the TLS code draws from one shared
random number generator, which the application creates from the entropy source of the board. Set it from
single-threaded startup, before the service is created, and delete it after the service is deleted:

```c
TlsRngObject* const rng = TlsRngMbedtlsCreate(mbedtls_platform_entropy_source);  // your entropy source
if ((rng == NULL) || (TlsMbedtlsRngInit(rng) != 0)) {
  // Without it every TLS handshake fails
}

// ... EebusServiceCreate(), EEBUS_SERVICE_START(), ..., EebusServiceDelete()

TlsMbedtlsRngDeinit();
```

mbedTLS has to be built with a configuration that the backend can work with. `examples/freertos_lwip/config/` has one.

What the backend needs from the configuration:

- TLS 1.2 (`MBEDTLS_SSL_PROTO_TLS1_2`) with ECDHE and ECDSA certificates on the curve secp256r1, as the backend caps the
  version and offers only that curve.
- `MBEDTLS_SHA1_C` for the SKI of the peer, which the backend takes from the certificate in the verify callback during
  the handshake, and for the Websocket upgrade.
- `MBEDTLS_ECP_RESTARTABLE` for the stepwise handshake of the TLS client, see `tls_mbedtls.c`.

Everything else is optional. PSA (`MBEDTLS_PSA_CRYPTO_C`) is not needed with mbedTLS 3.6, and RSA is needed only if a peer
or a CA chain uses RSA certificates. The example configuration lists what can be switched off to save ROM, in its section
"What can be sacrificed for ROM". Test the TLS handshake with every peer after switching an option off, as a missing
option shows up at run time.

#### mbedTLS 4.x

The backend builds with mbedTLS 4 as well. What differs is in `tls_mbedtls_v3.c` and `tls_mbedtls_v4.c`, and in
`tls_rng_mbedtls_v3.c` and `tls_rng_mbedtls_v4.c` for the random number generator. All four are in the build: each
checks `MBEDTLS_VERSION_MAJOR` and the one of a pair that does not match is empty. They implement the five functions of
`tls_mbedtls_version.h`, so `tls_mbedtls.c` and `tls_rng_mbedtls.c` are the same for both. What changes:

| | mbedTLS 3.6 | mbedTLS 4.x |
|---|---|---|
| Random numbers of the TLS code | `mbedtls_ssl_conf_rng()` with the generator of `TlsMbedtlsRngInit()` | The PSA random generator, which mbedTLS draws from by itself. There is no RNG callback. |
| The generator object | `TlsRngMbedtlsCreate(entropy_source)`, CTR_DRBG seeded from the entropy pool | `TlsRngMbedtlsCreate(entropy_source)` as well, but the parameter is not used: it initializes PSA and draws with `psa_generate_random()` |
| Entropy of the board | The entropy source that you pass to `TlsRngMbedtlsCreate()` | `mbedtls_platform_get_entropy()` (`MBEDTLS_PSA_DRIVER_GET_ENTROPY`) or `mbedtls_psa_external_get_random()` (`MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG`), which your firmware defines |
| Private key | `mbedtls_pk_parse_key()` with an RNG | `mbedtls_pk_parse_key()` without one |
| SHA-1 | `mbedtls_sha1()` | `psa_hash_compute()`, needs `PSA_WANT_ALG_SHA_1` |
| Steps of the ECC computation | `mbedtls_ecp_set_max_ops()` | `psa_interruptible_set_max_ops()` |

The call that sets up the generator is the same with both versions. With mbedTLS 4 the entropy source that it takes is
not used, so pass NULL or keep passing the one of the board: it is ignored.

What mbedTLS 4 has to be built with, beyond the list above:

- **Threading: `MBEDTLS_THREADING_C` and an implementation**, `MBEDTLS_THREADING_PTHREAD` or, on a firmware,
  `mbedtls_threading_set_alt()` with the mutexes of the RTOS. mbedTLS 4 parses certificates and keys and draws random
  numbers through PSA, whose state is shared by all connections, and the server and the client handshake on threads of
  their own. Without it the handshake may fail at random. mbedTLS 3.6 without `MBEDTLS_USE_PSA_CRYPTO` has no such
  state, so its configuration needs no threading for this.
- **Entropy**, as in the table: without a source `psa_crypto_init()` fails and so does `TlsRngMbedtlsCreate()`.
- The PSA algorithms for ECDHE, ECDSA, SHA-1 and SHA-256 on secp256r1, and `MBEDTLS_ECP_RESTARTABLE` if the TLS client
  should handshake in steps.

Limits of the support for mbedTLS 4:

- **`psa_interruptible_set_max_ops()` is a beta API** of mbedTLS 4 and may change. Like `mbedtls_ecp_set_max_ops()`
  it sets one value for the whole process, not for a connection.
- **`TlsMbedtlsRngDeinit()` does not deinitialize PSA**, as other code of the firmware may use it.
- **The configuration of the `freertos_lwip` example is for mbedTLS 3.6.** mbedTLS 4 splits it into `mbedtls_config.h`
  for the TLS and `crypto_config.h` for the algorithms, so the example has to be redone for it.

If lwIP is built with `LWIP_NETCONN_SEM_PER_THREAD` (which `LWIP_NETCONN_FULLDUPLEX` needs), define
`EEBUS_FREERTOS_LWIP_THREAD_SEM` for the target that builds the library sources:

```cmake
target_compile_definitions(my_eebus PRIVATE EEBUS_FREERTOS_LWIP_THREAD_SEM)
```

lwIP gives a thread a netconn semaphore the first time that it makes a blocking socket call, and the library creates and
ends a thread for every connection. With the macro, a library thread calls `sys_thread_sem_free()` before it ends, so
that the semaphore is released. Without it every connection that ends leaks one FreeRTOS semaphore. The macro is not
tied to `OPTION_NATIVE_SOCKET`: it is needed with the `LWIP` sockets and with `EXTERNAL` sockets that sit on lwIP, in
both cases for any `OPTION_FREERTOS_MDNS_BACKEND`. The port of lwIP has to provide `sys_thread_sem_free()`, see
`arch/sys_arch.[ch]` in the list of what the project has to provide in `examples/freertos_lwip/README.md`. A FreeRTOS
build without lwIP leaves the macro undefined, and the thread code then does not include any lwIP header.

The library prints every number with `PRIu64` or `PRId64`, which expand to `%llu` and `%lld`, so the printf family of the
C library has to support `long long`. The nano variant of newlib (`-specs=nano.specs`) does not: it prints the length
modifier and drops the number, so `{"waiting":60000}` becomes `{"waiting":lu}`. Nothing fails at build time, and the peer
rejects the JSON. Either link the full newlib, or replace the printf functions at link time by a small printf that has
`long long`, for example [eyalroz/printf](https://github.com/eyalroz/printf), with `-Wl,--wrap=<name>` for `printf`,
`vprintf`, `sprintf`, `vsprintf`, `snprintf` and `vsnprintf`. Also wrap the other functions of the C library that reach
the printf engine (`puts`, `fprintf`, the assert message, `strftime` through `sniprintf`), or the engine of nano stays
linked next to the small one.

### Tunables

Each of them can be set with a compile definition, see `websocket_native_config.h` and `websocket_native.h`:

| Macro | Default | Meaning |
|---|---|---|
| `EEBUS_NATIVE_MAX_CONCURRENT_HANDSHAKES` | 2 (4 with POSIX or Winsock) | Inbound connections that are in their TLS handshake at once. Each holds a TLS context and a thread. |
| `EEBUS_NATIVE_LISTEN_BACKLOG` | 4 (8 with POSIX or Winsock) | Backlog of the listening socket |
| `EEBUS_NATIVE_WS_CONNECT_TIMEOUT_MS` | 10000 | Timeout of the TCP connect of the client |
| `EEBUS_NATIVE_WS_MAX_INPUT_MSG_SIZE` | 64 KiB | Largest reassembled WebSocket message |
| `EEBUS_NATIVE_WS_MAX_HEADER_LINE` | 512 | Longest line of the HTTP upgrade that is buffered |

## Why the sockets can be overridden

On Linux, macOS and Windows the socket API is the same on every machine, so `POSIX` and `WINSOCK` just work. On a
microcontroller the sockets are the part of the system that a product has already shaped, and that is why
`OPTION_NATIVE_SOCKET=EXTERNAL` exists.

### What the lwIP sockets of the library assume

`eebus_socket_lwip.c` is a mapping of the socket interface onto the lwIP sockets API. It works only if the lwIP port
is set up in a way that suits it:

- **`lwipopts.h`.** `LWIP_SOCKET` and `LWIP_DNS`, and `LWIP_DNS_SUPPORT_MDNS_QUERIES` to connect to a `.local` name.
  `LWIP_SO_REUSE`, because the listening socket sets `SO_REUSEADDR` and fails without it. `LWIP_NETCONN_FULLDUPLEX`,
  because one thread shuts a connection down while another is blocked reading it, and without it the teardown waits
  forever. `LWIP_TIMEVAL_PRIVATE 0` with `arch/cc.h` including `<sys/time.h>` and `<sys/select.h>`, because the code
  uses `struct timeval` and `fd_set`.
- **`errno`.** The code reads the `errno` of the C library, which is what lwIP sets with `LWIP_ERRNO_STDINCLUDE`. A port
  that keeps it in a thread local storage slot gives the wrong value, and then every would-block and every connection
  reset reads as a failure: the TLS handshake completes and the connection drops. This is fixed by defining
  `EEBUS_SOCKET_LWIP_GET_ERRNO`, but only if you know about it.
- **Memory.** The sockets, the UDP PCBs of the mDNS responder and the threads all come from the pools that the product
  sized. One PCB too few makes `socket()` of the mDNS browse socket fail without any message.

### Why a product may not want that

- **One socket layer in the firmware.** A product that has an HTTP client, MQTT or a console already has socket glue
  with its own locking, its own `errno`, its own connect timeouts, DNS handling, tracing and watchdog feeding. A second
  layer next to it duplicates that code and behaves differently from the first one in corner cases, which are the
  cases that show up only in the field: a connect to an unreachable host, a link that goes down in the middle of a
  handshake, a peer that stops answering.
- **The validated lwIP configuration stays as it is.** With `EXTERNAL` the WebSocket code asks nothing of `lwipopts.h`
  beyond what the product's own socket layer needs, instead of the product changing its stack to fit the library. The
  mDNS backend of lwIP (`OPTION_FREERTOS_MDNS_BACKEND=LWIP`) has options of its own, as its browse socket uses lwIP
  sockets directly: `LWIP_SO_REUSE` and `LWIP_SO_REUSE_RXTOALL` and a UDP PCB for it.
- **Other stacks and APIs.** The same two functions can be written on the netconn API, on a vendor stack, or on a
  stack that is not lwIP, without touching the library.
- **Control of resources.** The socket object is only a handle, so the RAM per connection is in the TLS context and
  the thread, but a product that wants to bound or trace the sockets, or choose the network interface, can do it in
  one place.

The reason is one behaviour and one set of options for the sockets of the whole firmware.

### Overriding the sockets

Select `OPTION_NATIVE_SOCKET=EXTERNAL`. The library then builds no socket file, and your firmware has to define the two
functions that `src/common/eebus_socket/eebus_socket.h` declares, or the link fails:

```c
EebusSocketObject* EebusSocketCreateConnection(const char* host, uint16_t port, unsigned long timeout_ms,
                                               int (*abort_cb)(void* ctx), void* abort_ctx);
EebusSocketObject* EebusSocketCreateListener(uint16_t port);
```

They return an `EebusSocketObject`, an object that points to a table of eight functions
(`EebusSocketInterface`, `eebus_socket_interface.h`). The three socket files of the library are the reference
implementations, a few hundred lines each. What they have to do:

- `EebusSocketCreateConnection()` connects in blocking mode, gives up after `timeout_ms`, and polls `abort_cb` about
  every 100 ms so that the library can interrupt it when the connection is closed. The host is a host name or an IPv4
  address in dotted-decimal notation. The mDNS browser of the library passes the address when it has resolved one.
- `EebusSocketCreateListener()` listens on all interfaces. The server can restart while connections of its previous run
  are still in `TIME_WAIT`, so the listening socket has to be bindable then.
- `socket_accept` returns a blocking socket. It may wait for a bounded time only and return
  `kEebusSocketErrorTryAgain`, for a stack where closing the listening socket does not wake it. It also returns
  `kEebusSocketErrorTryAgain` for an interrupted or aborted accept (`EINTR`, `EAGAIN`, `ECONNABORTED`, `EPROTO`),
  which the accept thread retries at once. Any other error has to be `kEebusSocketErrorFailed`: the thread then backs
  off, see [How it works](#how-it-works).
- `socket_recv` and `socket_send` return the number of bytes, or `kEebusSocketErrorTryAgain`,
  `kEebusSocketErrorConnReset` or `kEebusSocketErrorFailed`. Map the error codes of your stack to these three, as the
  rest of the code does not know any other.
- `socket_shutdown` wakes the threads that are blocked on the socket, and `socket_close` releases it.
- All the functions have to be thread-safe: one thread reads, another closes.

Then give the library the files through your own CMake:

```cmake
set(OPTION_NATIVE_SOCKET EXTERNAL)
include(third_party/openeebus/sources.cmake)
list(APPEND SOURCES my_eebus_sockets.c)   # built into the same target as the sources of the library
```

## The `freertos_lwip` example is a draft

`examples/freertos_lwip` shows what the pieces are and in which order they go. It is **a code draft to start the
application from, not a product**:

- It has **not been run on a target**. It builds with `arm-none-eabi-gcc` against FreeRTOS, lwIP and mbedTLS, and the
  sources of lwIP and mbedTLS build with its two configuration files, but the TLS handshake, the mDNS discovery and the
  sockets with that configuration have only been compiled.
- Its `lwipopts.h` and `mbedtls_user_config.h` are taken from a firmware and trimmed. Check each option against what
  your product needs, as that firmware uses some of them for other things.
- It uses the library lwIP sockets. A firmware that has its own socket layer should use `EXTERNAL` instead, and not
  adapt the product to the example.
- `board_random.c` is a list of ways to get random numbers on ESP32, STM32 and Atmel SAM, to copy from, and is not
  built. The device data (brand, model, serial number) are placeholders.
- It is one small heat pump with the LPC and MPC use cases, the SHIP role `auto` and callbacks that only have a comment
  where your logic goes. It has no storage of the device certificate or of the trusted SKIs, no user interface to trust
  a peer, and no recovery from a failed start.

Take `app/`, `config/` and `port/` into your project and replace them part by part:

1. The certificate and the private key of the device, from your own storage.
2. The entropy source for TLS (`port/`). TLS keys and the SHIP pairing depend on it, so `rand()` is not an option.
3. The device data and the use cases that your product has, with the listeners that connect them to the controller.
4. How a user trusts a peer (`EebusAppRegisterRemoteSki()`) and what happens to the trusted SKIs at a restart.
5. The sockets: keep `LWIP`, or move to `EXTERNAL` as above.
6. The options of lwIP and mbedTLS, to the ones that your product needs.
7. The stack sizes of the library threads, once you have measured them on your target.
