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
 * @brief lwIP options for the native Websocket backend (lwIP sockets) and the lwIP mDNS responder of OpenEEBUS on
 *        FreeRTOS
 *
 * Only the options that OpenEEBUS depends on are explained here. The values are those of a heat pump controller
 * (200 MHz ARM9) that runs LPC and MPC with one HEMS. Check the pool sizes against your own load with the lwIP
 * statistics (MEMP_STATS), the pools below are not minimal.
 *
 * The lwIP port for the target (arch/cc.h, arch/sys_arch.[ch]) is not part of the example. The per-thread semaphore
 * functions sys_thread_sem_get(), sys_thread_sem_alloc() and sys_thread_sem_free() come from port/lwip_thread_sem.c,
 * unless the port has them in arch/sys_arch.c, see LWIP_NETCONN_SEM_PER_THREAD below.
 */

#ifndef EXAMPLES_FREERTOS_LWIP_CONFIG_LWIPOPTS_H_
#define EXAMPLES_FREERTOS_LWIP_CONFIG_LWIPOPTS_H_

// clang-format off

// ---------- System ----------

#define NO_SYS                  0
#define SYS_LIGHTWEIGHT_PROT    1
#define LWIP_TCPIP_CORE_LOCKING 1
#define TCPIP_THREAD_STACKSIZE  1024

// Take the heap from the C library. Its malloc() has to be thread-safe, e.g. a wrapper around the FreeRTOS heap
// (pvPortMalloc() and vPortFree(), or heap_4 behind the newlib malloc()). MEM_SIZE below is then not used, and
// MEM_STATS is not available: read the FreeRTOS heap instead. port/freertos_heap.c routes malloc() to the FreeRTOS
// heap, see "One memory pool" in README.md.
#define MEM_LIBC_MALLOC 1
#define MEM_ALIGNMENT   4U

// struct timeval and fd_set come from the C library: arch/cc.h of the port includes <sys/time.h> and <sys/select.h>
#define LWIP_TIMEVAL_PRIVATE 0

// A literal #include <errno.h>: LWIP_ERRNO_INCLUDE macro-expands the operand, which breaks with newlib, where errno is
// a macro
#define LWIP_ERRNO_STDINCLUDE

// ---------- Sockets ----------

#define LWIP_SOCKET         1
#define LWIP_NETCONN        1
#define LWIP_NETIF_API      1
#define LWIP_COMPAT_SOCKETS 1
#define LWIP_SO_RCVTIMEO    1
#define LWIP_SO_SNDTIMEO    1
#define LWIP_SO_RCVBUF      1

// A thread has to be able to shut a TCP connection down while another thread is blocked reading it: the SHIP
// connection teardown joins the receive thread of a connection. Without full duplex, closing the netconn does not wake
// the reader and the teardown waits for it forever. lwIP needs the per-thread semaphores for it, and
// port/lwip_thread_sem.c provides them as sys_thread_sem_get(), sys_thread_sem_alloc() and sys_thread_sem_free().
// The library defines EEBUS_FREERTOS_LWIP_THREAD_SEM to call sys_thread_sem_free() before one of its threads ends, so
// that no semaphore leaks.
// (sys_sem_t is not defined yet when this file is read, hence void* and the cast.)
void* sys_thread_sem_get(void);
void sys_thread_sem_alloc(void);
void sys_thread_sem_free(void);
#define LWIP_NETCONN_FULLDUPLEX         1
#define LWIP_NETCONN_SEM_PER_THREAD     1
#define LWIP_NETCONN_THREAD_SEM_GET()   ((sys_sem_t*)sys_thread_sem_get())
#define LWIP_NETCONN_THREAD_SEM_ALLOC() sys_thread_sem_alloc()
#define LWIP_NETCONN_THREAD_SEM_FREE()  sys_thread_sem_free()

// The listening socket of eebus_socket_lwip.c sets SO_REUSEADDR and fails without it
#define LWIP_SO_REUSE 1

// ---------- IP, DNS and mDNS ----------

#define LWIP_IPV4 1

// Has to stay 0 as long as the netif has no IPv6 address. With IPv6 the mDNS responder of lwIP (apps/mdns/mdns.c)
// waits for an IPv6 probe to succeed as well, so it never finishes probing and never announces or answers.
#define LWIP_IPV6 0

#define LWIP_ARP                1
#define LWIP_ICMP               1
#define LWIP_IGMP               1
#define LWIP_UDP                1
#define LWIP_TCP                1
#define LWIP_RAW                0
#define LWIP_DHCP               1
#define LWIP_AUTOIP             (LWIP_DHCP)
#define LWIP_DHCP_AUTOIP_COOP   (LWIP_DHCP && LWIP_AUTOIP)
#define DHCP_DOES_ARP_CHECK     (LWIP_DHCP)
#define IP_FORWARD              0
#define LWIP_HAVE_LOOPIF        0
#define LWIP_NETIF_LOOPBACK     0

// The peers are found by their ".local" host names, which lwIP resolves through mDNS queries of its DNS client
// (eebus_socket_lwip.c needs LWIP_DNS_SUPPORT_MDNS_QUERIES for such a name, and that needs LWIP_MDNS_RESPONDER)
#define LWIP_DNS                      1
#define LWIP_DNS_SUPPORT_MDNS_QUERIES 1
#define LWIP_MDNS_RESPONDER           1
#define MDNS_MAX_SERVICES             4

// mdns_resp_add_netif() takes one client data slot of the netif
#define LWIP_NUM_NETIF_CLIENT_DATA 1

#define LWIP_NETIF_LINK_CALLBACK       1
#define LWIP_NETIF_STATUS_CALLBACK     1
#define LWIP_NETIF_EXT_STATUS_CALLBACK 1

// The mDNS browse socket of OpenEEBUS binds to port 5353 next to the PCB of the mDNS responder. LWIP_SO_REUSE only
// enables setsockopt(SO_REUSEADDR). It is SO_REUSE and SO_REUSE_RXTOALL that make udp_bind() accept the second bind and
// deliver a packet to both PCBs. Both default to 0, and then the browse socket cannot bind.
#define SO_REUSE         1
#define SO_REUSE_RXTOALL 1

// ---------- Pools ----------

// Not used with MEM_LIBC_MALLOC, it only keeps lwIP's own checks of the options satisfied
#define MEM_SIZE                 (128 * 1024ul)
#define MEMP_NUM_NETDB           4
#define MEMP_NUM_PBUF            128
#define MEMP_NUM_RAW_PCB         6
#define MEMP_NUM_TCP_PCB         16
#define MEMP_NUM_TCP_PCB_LISTEN  8
#define MEMP_NUM_TCP_SEG         32
#define MEMP_NUM_SYS_TIMEOUT     17
#define MEMP_NUM_NETBUF          10
#define MEMP_NUM_NETCONN         16
#define MEMP_NUM_TCPIP_MSG_API   16
#define MEMP_NUM_TCPIP_MSG_INPKT 16
#define PBUF_POOL_SIZE           100
#define PBUF_POOL_BUFSIZE        512

// DHCP, the DNS client and the mDNS responder hold one UDP PCB each, the DNS client needs one more for a moment when it
// picks a random port, and the mDNS browse socket of OpenEEBUS needs one. A pool that is one PCB short fails the
// socket() of the browse socket without any message.
#define MEMP_NUM_UDP_PCB 6

// ---------- TCP ----------

#define TCP_TTL                   255
#define TCP_QUEUE_OOSEQ           1
#define TCP_MSS                   1024
#define TCP_SND_BUF               2048
#define TCP_SND_QUEUELEN          (4 * TCP_SND_BUF / TCP_MSS)
#define TCP_SNDLOWAT              (TCP_SND_BUF / 2)
#define TCP_WND                   (8 * TCP_MSS)
#define TCP_MAXRTX                12
#define TCP_SYNMAXRTX             4
#define TCP_LISTEN_BACKLOG        1
#define TCPIP_MBOX_SIZE           128
#define DEFAULT_TCP_RECVMBOX_SIZE 36

// ---------- Statistics ----------

#define LWIP_STATS         1
#define LWIP_STATS_DISPLAY 0
#define LINK_STATS         0
#define IP_STATS           0
#define ICMP_STATS         0
#define IGMP_STATS         0
#define IPFRAG_STATS       0
#define UDP_STATS          0
#define TCP_STATS          0
#define MEM_STATS          0
#define MEMP_STATS         1
#define PBUF_STATS         0
#define SYS_STATS          1

// clang-format on

#endif  // EXAMPLES_FREERTOS_LWIP_CONFIG_LWIPOPTS_H_
