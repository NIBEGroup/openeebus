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
 * @brief The C library allocator on the FreeRTOS heap: one memory pool for the whole firmware
 *
 * OpenEEBUS allocates with pvPortMalloc() (EEBUS_MALLOC), but lwIP (MEM_LIBC_MALLOC) and mbedTLS (calloc) call the
 * C library. Left alone, newlib serves them from its own _sbrk() heap, a second pool that knows
 * nothing about the FreeRTOS heap, the stacks of the threads or the RAM that the linker script keeps for the Ethernet
 * DMA, and that can grow into them. The link flags in CMakeLists.txt (-Wl,--wrap=malloc, ...) redirect every call of
 * malloc(), calloc(), realloc() and free(), and of the re-entrant _r versions that newlib's own code calls, to the
 * functions below, so that everything draws from the FreeRTOS heap and _sbrk() is never used.
 *
 * Requirements: a 32-bit target, heap_4 or heap_5 (thread-safe, and realloc() reads the block header of those), and
 * configSUPPORT_DYNAMIC_ALLOCATION 1. Size configTOTAL_HEAP_SIZE for everything: lwIP, mbedTLS, the library and the
 * thread stacks. Like pvPortMalloc(), these functions must not be called from an interrupt.
 */

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/reent.h>

#include "FreeRTOS.h"
#include "task.h"

_Static_assert(sizeof(size_t) == 4, "HeapUsableSize() knows the block header of heap_4 on a 32-bit target only");

// heap_4 and heap_5 put a header of two words before every block: the pointer to the next free block and the size of
// the block with the header. The top bit of the size marks the block as allocated.
#define HEAP_BLOCK_HEADER_SIZE 8U
#define HEAP_BLOCK_ALLOCATED 0x80000000U

/**
 * @brief Returns the number of bytes that the block of a pointer from pvPortMalloc() can hold.
 * @param ptr Pointer that pvPortMalloc() returned
 * @return Size of the block without its header
 */
static size_t HeapUsableSize(const void* ptr) {
  const uint32_t block_size = *((const uint32_t*)ptr - 1);
  return (size_t)(block_size & ~HEAP_BLOCK_ALLOCATED) - HEAP_BLOCK_HEADER_SIZE;
}

/**
 * @brief Allocates a block from the FreeRTOS heap and sets errno on failure.
 * @param size Number of bytes
 * @return The block, or NULL if the heap is exhausted (or @p size is 0 and the heap returns NULL)
 */
static void* HeapMalloc(size_t size) {
  void* const ptr = pvPortMalloc(size);
  if ((ptr == NULL) && (size != 0)) {
    errno = ENOMEM;
  }

  return ptr;
}

/**
 * @brief Allocates a zeroed array from the FreeRTOS heap.
 * @param nmemb Number of elements
 * @param size Size of an element
 * @return The block, or NULL if the heap is exhausted or the size overflows
 */
static void* HeapCalloc(size_t nmemb, size_t size) {
  if ((nmemb != 0) && (size > SIZE_MAX / nmemb)) {
    errno = ENOMEM;
    return NULL;
  }

  const size_t total = nmemb * size;
  void* const ptr    = HeapMalloc(total);
  if (ptr != NULL) {
    memset(ptr, 0, total);
  }

  return ptr;
}

/**
 * @brief Resizes a block of the FreeRTOS heap. The block stays where it is if it is large enough already.
 * @param ptr Block from this heap, or NULL
 * @param size New size, 0 frees the block
 * @return The block, a new one with the old data copied, or NULL if @p size is 0 or the heap is exhausted (the old
 *         block is kept then)
 */
static void* HeapRealloc(void* ptr, size_t size) {
  if (ptr == NULL) {
    return HeapMalloc(size);
  }

  if (size == 0) {
    vPortFree(ptr);
    return NULL;
  }

  const size_t old_size = HeapUsableSize(ptr);
  if (size <= old_size) {
    return ptr;
  }

  void* const new_ptr = HeapMalloc(size);
  if (new_ptr != NULL) {
    memcpy(new_ptr, ptr, old_size);
    vPortFree(ptr);
  }

  return new_ptr;
}

void* __wrap_malloc(size_t size) {
  return HeapMalloc(size);
}

void* __wrap_calloc(size_t nmemb, size_t size) {
  return HeapCalloc(nmemb, size);
}

void* __wrap_realloc(void* ptr, size_t size) {
  return HeapRealloc(ptr, size);
}

void __wrap_free(void* ptr) {
  vPortFree(ptr);
}

void* __wrap__malloc_r(struct _reent* r, size_t size) {
  (void)r;
  return HeapMalloc(size);
}

void* __wrap__calloc_r(struct _reent* r, size_t nmemb, size_t size) {
  (void)r;
  return HeapCalloc(nmemb, size);
}

void* __wrap__realloc_r(struct _reent* r, void* ptr, size_t size) {
  (void)r;
  return HeapRealloc(ptr, size);
}

void __wrap__free_r(struct _reent* r, void* ptr) {
  (void)r;
  vPortFree(ptr);
}
