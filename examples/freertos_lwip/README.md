# FreeRTOS + lwIP + mbedTLS example
Shows how to run OpenEEBUS on a microcontroller without an operating system socket layer and without libwebsockets:
the SHIP transport is the native backend (`OPTION_WEBSOCKET_BACKEND=NATIVE_WEBSOCKETS`, `src/ship/websocket/native`) on lwIP sockets
and mbedTLS, and mDNS is the responder of lwIP (`OPTION_FREERTOS_MDNS_BACKEND=LWIP`). See
[Native WebSocket Backend](../../docs/native_websocket.md) for how to switch to it and why a product may replace the
sockets.

**This is a code draft to start your application from, not a finished product.**
Copy `app/`, `config/` and `port/` into your project and replace the placeholders, the certificate handling, the entropy
source, the trust handling and the options of lwIP and mbedTLS with your own, as that document lists.
The configuration is that of a heat pump controller (ARM926EJ-S, 200 MHz) running the LPC and MPC use cases.

```
freertos_lwip/
├── CMakeLists.txt                 library: OpenEEBUS + backends + the files below
├── config/
│   ├── lwipopts.h                 lwIP options and why each of them is needed
│   └── mbedtls_user_config.h      mbedTLS 3.6 configuration (TLS 1.2, ECDHE, ECDSA/RSA certificates);
│   │                              the end of it lists the options that can be dropped to save ROM
├── port/
│   ├── platform_entropy.[ch]      entropy source and mbedtls_ms_time() for mbedTLS
│   ├── lwip_thread_sem.c          the per-thread netconn semaphore that LWIP_NETCONN_FULLDUPLEX needs
│   ├── freertos_heap.c            malloc() and free() of the C library on the FreeRTOS heap (one memory pool)
│   ├── board_random.h             the hardware random number generator that the board provides
│   └── board_random.c             BoardRandomFill() for ESP32, STM32 and Atmel SAM, to copy (not built)
└── app/
    ├── eebus_app.h                a small heat pump: LPC and MPC
    ├── eebus_app.c                the sequence from the RNG to the start and stop of the service
    ├── cs_lpc_approver.[ch]       decides on the limits that a peer wants to write for LPC
    ├── cs_lpc_listener.[ch]       callbacks of the LPC use case, with a comment where your logic goes
    └── mu_mpc_listener.[ch]       callbacks of the MPC use case, with a comment where your logic goes
```

## What the project has to provide
* FreeRTOS, as the target `freertos_kernel`.
* lwIP, as the target `lwip`, built with `config/lwipopts.h` and its port for the target (`arch/cc.h`,
  `arch/sys_arch.[ch]`):
  * `arch/cc.h` includes `<sys/time.h>` and `<sys/select.h>`, because `LWIP_TIMEVAL_PRIVATE` is 0, and does not
    define `LWIP_PROVIDE_ERRNO` (the stock `cc.h` of the STM32Cube lwIP port does: use your own copy that does not, so
    that lwIP and the library read the same `errno`);
  * `sys_thread_sem_get()`, `sys_thread_sem_alloc()` and `sys_thread_sem_free()`, which `LWIP_NETCONN_FULLDUPLEX`
    needs: `port/lwip_thread_sem.c` implements them with FreeRTOS thread local storage pointer 0
    (`configNUM_THREAD_LOCAL_STORAGE_POINTERS` at least 1), unless your lwIP port has them in `arch/sys_arch.c`;
  * the C library `malloc()` is thread-safe and draws from the FreeRTOS heap (`MEM_LIBC_MALLOC`), see [One memory pool](#one-memory-pool).
* mbedTLS 3.6, as the targets `mbedtls`, `mbedcrypto` and `mbedx509`, built with
  `-DMBEDTLS_CONFIG_FILE='"mbedtls_user_config.h"'` and `config/` on the include path.
  Do not name your own file `mbedtls_config.h`: mbedTLS looks for a quoted include next to its own header first and
  finds the default one there.
* `BoardRandomFill()` (see `port/board_random.h`): bytes from the hardware random number generator. TLS keys and the
  pairing of SHIP depend on it, so `rand()` is not an option.
* The time of the C library, for the timestamp of the debug output (`DebugPrintf()` in `src/common/debug.c`): the
  `gettimeofday()` syscall (with newlib `_gettimeofday()`, which the project implements, e.g. from the RTC or the tick
  count) and `localtime_r()`, which newlib has. Without a time zone (`TZ` not set) the time is UTC. If the
  project has no `_gettimeofday()` (and links no stub such as libnosys), the link ends with an undefined reference.
* A netif with an address (DHCP or static) before `EebusAppOpen()`.

## One memory pool
OpenEEBUS allocates with `pvPortMalloc()`, but lwIP (`MEM_LIBC_MALLOC`) and mbedTLS (`calloc()`) call the
C library. With newlib that is a second heap behind `_sbrk()`, which knows nothing about the FreeRTOS heap, the thread
stacks or the RAM that the Ethernet DMA uses, and which can grow into them. The preferred setup is **one pool, the
FreeRTOS heap**, for everything:

* `port/freertos_heap.c` implements `__wrap_malloc`, `__wrap_calloc`, `__wrap_realloc`, `__wrap_free` and the `_r`
  versions that newlib calls itself, on `pvPortMalloc()` and `vPortFree()`.
* `CMakeLists.txt` links it and passes `-Wl,--wrap=malloc` and the other seven `--wrap` flags to the target that links
  `openeebus_freertos_lwip`. It is on by default (`OPTION_FREERTOS_HEAP_WRAP`).
* Nothing else is needed for lwIP and mbedTLS: `MEM_LIBC_MALLOC` in `config/lwipopts.h` and
  `MBEDTLS_PLATFORM_MEMORY` in `config/mbedtls_user_config.h` already call `malloc()`/`calloc()`, and the wraps send
  those calls to the FreeRTOS heap. `MEM_SIZE` of lwIP is not used then.

What the project has to set:

* `configSUPPORT_DYNAMIC_ALLOCATION 1` and `heap_4.c` or `heap_5.c` (thread-safe; the wrapped `realloc()` reads their
  block header, on a 32-bit target).
* `configTOTAL_HEAP_SIZE` for everything: lwIP, mbedTLS, the library and the stacks of its threads.
* The memory of the C library heap (`_sbrk()`, the `.heap` section of the linker script) is not used any more. It can be
  made small.

The allocators must not be called from an interrupt, as `pvPortMalloc()` cannot. Switch the option off
(`-DOPTION_FREERTOS_HEAP_WRAP=OFF`) if the project routes the C library to the FreeRTOS heap already, or hooks the
allocators of lwIP and mbedTLS one by one (`mbedtls_platform_set_calloc_free()` and a `malloc` macro in
`lwipopts.h`).
Check the result with `arm-none-eabi-nm firmware.elf | grep -E ' (malloc|_malloc_r|_sbrk)$'`: `malloc` should be
absent and `_sbrk` unreferenced.

## Use
```cmake
add_subdirectory(third_party/openeebus/examples/freertos_lwip)
target_link_libraries(firmware PRIVATE openeebus_freertos_lwip)
```
`OPTION_EXAMPLE_CONFIG_DIR` points the library at your own copies of `lwipopts.h` and `mbedtls_user_config.h`.

```c
#include "app/eebus_app.h"
#include "src/ship/tls_certificate/tls_certificate.h"

// PEM or DER of the certificate and the private key of the device, e.g. from the flash
TlsCertificateObject* const cert = TlsCertificateParseX509KeyPair(cert_pem, cert_pem_size, key_pem, key_pem_size);
EebusApp* const app              = EebusAppOpen(4712, cert);

// The user trusts a peer by its SKI, from a menu for example
EebusAppRegisterRemoteSki(app, "22ba544730c19c61676c35e1aefe444b36674b5b");

// The measurement that the MPC use case reports, in W scaled by 10^(-2)
EebusAppSetPowerTotal(app, 99000);

// ...
EebusAppClose(app);
TlsCertificateDelete(cert);
```
The device brand, model and serial number in `app/eebus_app.c` are placeholders.

## Configuration pitfalls
Each of them has a comment at the option in `config/`:
* `LWIP_IPV6` has to be 0 as long as the netif has no IPv6 address, otherwise the mDNS responder never finishes
  probing and stays silent.
* One UDP PCB too few (`MEMP_NUM_UDP_PCB`) makes `socket()` of the mDNS browse socket fail without any message.
* `SO_REUSE` and `SO_REUSE_RXTOALL`, not only `LWIP_SO_REUSE`, are what lets the browse socket bind to port 5353 next to
  the responder. `udp_bind()` also wants `SOF_REUSEADDR` on the PCB of the responder, which some lwIP versions (2.1.2)
  do not set: the mDNS backend sets it after `mdns_resp_init()`, so lwIP needs no patch.
* Without `LWIP_NETCONN_FULLDUPLEX` closing a connection does not wake the thread that is blocked reading it, and the
  teardown of the SHIP connection waits for it forever.
* `MBEDTLS_ECP_RESTARTABLE` has to be set: the backend offers only secp256r1 and splits the elliptic curve work of the
  TLS client into steps, see `tls_mbedtls.c`.
* The sockets of the library (`eebus_socket_lwip.c`) read the `errno` that lwIP sets. If the lwIP port keeps it somewhere else, for example in a
  thread local storage slot, it reads the wrong value and every would-block or connection reset looks like a failure: the
  TLS handshake completes and the connection then drops. Define `EEBUS_SOCKET_LWIP_GET_ERRNO` as the name of the function
  that returns the errno of the calling thread (for example `-DEEBUS_SOCKET_LWIP_GET_ERRNO=sys_arch_errno` if the port has such a function).
