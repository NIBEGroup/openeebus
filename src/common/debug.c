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
 * @brief Debug functions implementation
 */

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#ifdef _WIN32
#include <sys/timeb.h>
#include <windows.h>
#else
#include <sys/time.h>
#endif

/* Timestamp format matches libwebsockets' own debug log style: seconds
 * printed as ss.ssss (fractional seconds), not just whole seconds. */
void DebugPrintf(const char* format, ...) {
  char timestamp_buf[40] = "";
  time_t now             = 0;
  long frac_usec         = 0;

#ifdef _WIN32
  struct __timeb64 tb;
  _ftime64_s(&tb);
  now       = (time_t)tb.time;
  frac_usec = (long)tb.millitm * 1000L;
#else
  struct timeval tv;
  gettimeofday(&tv, NULL);
  now       = tv.tv_sec;
  frac_usec = (long)tv.tv_usec;
#endif

  // The re-entrant variants fill a buffer of the caller, as localtime() shares one buffer between all threads
  struct tm tm_now;
#ifdef _WIN32
  const int is_time_ok = (localtime_s(&tm_now, &now) == 0);
#else
  const int is_time_ok = (localtime_r(&now, &tm_now) != NULL);
#endif  // _WIN32

  if (is_time_ok) {
    char hm_buf[8];
    strftime(hm_buf, sizeof(hm_buf), "%H:%M", &tm_now);
    snprintf(timestamp_buf, sizeof(timestamp_buf), "%s:%02d.%04d", hm_buf, tm_now.tm_sec, (int)(frac_usec / 100));
  }

  printf("%s ", timestamp_buf);

  va_list args;
  va_start(args, format);
  vprintf(format, args);
  va_end(args);
}

void DebugHexdump(void* data, size_t data_size) {
#ifndef GTEST
  const uint8_t* const bytes = (const uint8_t*)data;

  for (size_t i = 0; i < data_size; i += 16) {
    size_t j;

    printf("%04zx: ", i);
    for (j = 0; j < 16; j++) {
      if (i + j < data_size) {
        printf("%02x ", bytes[i + j]);
      } else {
        printf("   ");
      }
    }

    printf(" ");
    for (j = 0; j < 16 && i + j < data_size; j++) {
      const uint8_t c = bytes[i + j];
      printf("%c", (c >= 32 && c < 127) ? (char)c : '.');
    }

    printf("\n");
  }

#else
  (void)data;
  (void)data_size;
#endif  // GTEST
}
