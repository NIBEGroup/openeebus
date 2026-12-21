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
 * @brief The per-thread netconn semaphore of lwIP (LWIP_NETCONN_SEM_PER_THREAD), which LWIP_NETCONN_FULLDUPLEX needs.
 *
 * The semaphore of a thread is kept in the FreeRTOS thread local storage pointer 0, so
 * configNUM_THREAD_LOCAL_STORAGE_POINTERS has to be at least 1. lwipopts.h maps the LWIP_NETCONN_THREAD_SEM_* macros to
 * these functions. A project whose lwIP port has them already (arch/sys_arch.c) can leave this file out.
 */

#include "FreeRTOS.h"
#include "lwip/mem.h"
#include "lwip/opt.h"
#include "lwip/sys.h"
#include "task.h"

#define LWIP_NETCONN_SEM_TLS_INDEX 0

static sys_sem_t* SemGetRaw(void) {
  return (sys_sem_t*)pvTaskGetThreadLocalStoragePointer(NULL, LWIP_NETCONN_SEM_TLS_INDEX);
}

/** Allocates the semaphore of the calling thread. Does nothing if it exists. */
void sys_thread_sem_alloc(void) {
  if (SemGetRaw() != NULL) {
    return;
  }

  sys_sem_t* const sem = (sys_sem_t*)mem_malloc(sizeof(sys_sem_t));
  LWIP_ASSERT("sys_thread_sem_alloc: out of mem", sem != NULL);
  if (sem == NULL) {
    return;
  }

  const err_t err = sys_sem_new(sem, 0);
  LWIP_ASSERT("sys_thread_sem_alloc: sys_sem_new failed", err == ERR_OK);
  if (err != ERR_OK) {
    mem_free(sem);
    return;
  }

  vTaskSetThreadLocalStoragePointer(NULL, LWIP_NETCONN_SEM_TLS_INDEX, (void*)sem);
}

/**
 * Returns the semaphore of the calling thread and allocates it on first use, so that a thread, however it was created
 * (CMSIS, EebusThreadCreate(), sys_thread_new()), does not have to call an init function. It returns void*, as
 * lwipopts.h is read before sys_sem_t is defined, and the macro there casts it.
 */
void* sys_thread_sem_get(void) {
  sys_sem_t* sem = SemGetRaw();
  if (sem == NULL) {
    sys_thread_sem_alloc();
    sem = SemGetRaw();
  }

  return sem;
}

/**
 * Frees the semaphore of the calling thread, if there is one. A thread that is created and destroyed again and again
 * (the connection threads, see EebusThreadTask() in eebus_thread_freertos.c) calls it before it exits, or every cycle
 * leaks one semaphore.
 */
void sys_thread_sem_free(void) {
  sys_sem_t* const sem = SemGetRaw();
  if (sem == NULL) {
    return;
  }

  sys_sem_free(sem);
  mem_free(sem);
  vTaskSetThreadLocalStoragePointer(NULL, LWIP_NETCONN_SEM_TLS_INDEX, NULL);
}
