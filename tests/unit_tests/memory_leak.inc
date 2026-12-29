#ifndef TESTS_UNIT_TESTS_MEMORY_LEAK_INC_
#define TESTS_UNIT_TESTS_MEMORY_LEAK_INC_

#include <iostream>
#include <map>
#include <mutex>

#include "src/common/eebus_malloc.h"

typedef struct AllocInfo AllocInfo;

struct AllocInfo {
  size_t size;
  std::string file_name;
  int line;
};

static std::mutex heap_mutex;
static size_t heap_used = 0;
std::map<void*, AllocInfo> heap_used_table;

// Allocations that may still succeed before test_malloc() starts to fail. A negative value (the default) never fails.
static int test_malloc_fail_after = -1;

void* test_malloc(size_t size, const char* file_name, int line) {
  std::lock_guard l(heap_mutex);
  if (test_malloc_fail_after == 0) {
    return nullptr;
  }

  if (test_malloc_fail_after > 0) {
    --test_malloc_fail_after;
  }

  void* const p = malloc(size);
  if (p == nullptr) {
    return nullptr;
  }

  heap_used_table[p] = {size, std::string{file_name}, line};
  heap_used += size;
  return p;
}

void test_free(void* p) {
  std::lock_guard l(heap_mutex);
  free(p);
  heap_used -= heap_used_table[p].size;
  heap_used_table.erase(p);
}

/**
 * @brief Makes test_malloc() fail after a given number of successful allocations, to test out-of-memory handling.
 *
 * Each successful allocation uses up one of the `count` allowed ones. Once none is left, every further allocation
 * returns nullptr until the failure is disabled or set again. Freeing memory is not affected.
 * The setting is shared by all threads and is protected by the same mutex as the allocation table.
 *
 * @param count Number of allocations that still succeed. 0 makes the next allocation fail, a negative value disables
 *        the failure (this is the initial state)
 */
void AllocatorFailAfter(int count) {
  std::lock_guard l(heap_mutex);
  test_malloc_fail_after = count;
}

/**
 * @brief Counts the allocations made with test_malloc() that have not been freed yet.
 *
 * Use it to find leaks, e.g. expect the same value before and after the code under test, or 0 at the end of a test.
 * The count is of allocations, not of bytes. It is protected by the same mutex as the allocation table.
 *
 * @return Number of live allocations
 */
size_t AllocatorLiveCount() {
  std::lock_guard l(heap_mutex);
  return heap_used_table.size();
}

void CheckForMemoryLeaks() {
  if (heap_used != 0) {
    std::cout << "Memory leaks detected for:\n";
    for (const auto& [key, value] : heap_used_table) {
      std::cout << value.file_name << ", " << value.line << "\n";
    }
  }

  heap_used_table.clear();
  heap_used = 0;
}

#endif  // TESTS_UNIT_TESTS_MEMORY_LEAK_INC_
