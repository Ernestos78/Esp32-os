// SPDX-License-Identifier: GPL-3.0-or-later
// mem.h — one allocation policy for the whole firmware.
//
// Internal DRAM is a scarce, DMA-capable resource that FreeRTOS stacks, the
// Wi-Fi/LWIP stacks and the I2S/SPI descriptors must never be starved of. Every
// large transient buffer (JPEG frames, PCM, HTTP/TLS bodies, JSON trees, long
// chat strings) therefore goes to PSRAM first and only falls back to internal
// RAM when PSRAM is absent or full.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include <string>
#include "esp_heap_caps.h"

namespace mem {

inline bool psram_present() {
  static int8_t cached = -1;
  if (cached < 0) cached = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0 ? 1 : 0;
  return cached == 1;
}

// PSRAM first, internal RAM as a safety net (a full PSRAM must degrade, not break).
inline void *alloc(size_t n) {
  if (n == 0) return nullptr;
  if (psram_present()) {
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
  }
  return heap_caps_malloc(n, MALLOC_CAP_8BIT);
}

inline void *alloc_zero(size_t n) {
  void *p = alloc(n);
  if (p) memset(p, 0, n);
  return p;
}

// True when `n` bytes look allocatable without hitting the allocator's abort()
// path (std::string reserve -> PsramAllocator, -fno-exceptions). Callers use it
// to fail gracefully with code -2 instead of resetting the firmware.
inline bool can_alloc(size_t n) {
  if (psram_present() && heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) >= n) return true;
  return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) >= n + 24576;   // keep Wi-Fi/TLS/FreeRTOS headroom
}

inline void *alloc_dma(size_t n) {
  void *p = heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_malloc(n, MALLOC_CAP_8BIT);   // last resort: still better than NULL
  return p;
}

inline void release(void *p) {
  if (p) heap_caps_free(p);
}

// std::allocator-compatible pool so std::string / std::vector can live in PSRAM.
template <typename T>
struct PsramAllocator {
  using value_type = T;
  PsramAllocator() = default;
  template <typename U> PsramAllocator(const PsramAllocator<U> &) noexcept {}

  T *allocate(size_t n) {
    if (n > SIZE_MAX / sizeof(T)) {
#if defined(__cpp_exceptions) || defined(__EXCEPTIONS)
      throw std::bad_alloc();
#else
      abort();
#endif
    }
    void *p = alloc(n * sizeof(T));
    if (!p) {
#if defined(__cpp_exceptions) || defined(__EXCEPTIONS)
      throw std::bad_alloc();
#else
      abort();   /* ESP-IDF builds with -fno-exceptions: fail loudly, never silently */
#endif
    }
    return static_cast<T *>(p);
  }
  void deallocate(T *p, size_t) noexcept { release(p); }

  template <typename U> bool operator==(const PsramAllocator<U> &) const noexcept { return true; }
  template <typename U> bool operator!=(const PsramAllocator<U> &) const noexcept { return false; }
};

using PsString = std::basic_string<char, std::char_traits<char>, PsramAllocator<char>>;

}  // namespace mem

#ifdef __has_include
#if __has_include("cJSON.h")
#include "cJSON.h"
namespace mem {
// Route the JSON trees (model lists, chat responses) through the same policy.
inline void *cjson_alloc(size_t n) { return alloc(n); }
inline void cjson_free(void *p) { release(p); }
inline void cjson_use_psram() {
  static bool done = false;
  if (done) return;
  done = true;
  cJSON_Hooks hooks;
  hooks.malloc_fn = &mem::cjson_alloc;
  hooks.free_fn = &mem::cjson_free;
  cJSON_InitHooks(&hooks);
}
}  // namespace mem
#endif
#endif
