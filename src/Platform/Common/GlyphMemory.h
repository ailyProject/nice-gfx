#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#elif defined(ARDUINO_ARCH_ESP8266) || defined(ARDUINO_ARCH_RP2040)
#include <Arduino.h>
#elif defined(ARDUINO_ARCH_CI13XX)
#include <FreeRTOS.h>
#elif defined(__arm__) && (defined(ARDUINO_ARCH_SAMD) || defined(ARDUINO_ARCH_STM32))
#include <unistd.h>
#endif

namespace nice_gfx { namespace platform {

struct GlyphMemory {
  void *data;
  size_t bytes;
};

// The budget includes the cache object. Leave space for the application and
// avoid consuming a large fraction of the last contiguous block.
template<class Allocate>
inline GlyphMemory allocateGlyphBlock(size_t available, size_t largest, Allocate allocate) {
  for (size_t bytes = 16 * 1024; bytes >= 1024; bytes /= 2) {
    if (bytes > available / 32 || bytes > largest / 4) continue;

    if (void *data = allocate(bytes)) return {data, bytes};
  }

  return {};
}

inline GlyphMemory allocateGlyphMemory(bool allowPsram) {
  (void)allowPsram;

#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
  auto fromHeap = [](uint32_t caps) {
    return allocateGlyphBlock(heap_caps_get_free_size(caps), heap_caps_get_largest_free_block(caps),
                              [caps](size_t bytes) { return heap_caps_malloc(bytes, caps); });
  };

  if (allowPsram) {
    GlyphMemory external = fromHeap(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (external.data) return external;
  }

  return fromHeap(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#elif defined(__wasi__)
  return {::malloc(8192), 8192};
#elif defined(ARDUINO_ARCH_ESP8266)
  return allocateGlyphBlock(ESP.getFreeHeap(), ESP.getMaxFreeBlockSize(), ::malloc);
#elif defined(ARDUINO_ARCH_RP2040) && !defined(ARDUINO_ARCH_MBED)
  const size_t available = rp2040.getFreeHeap();

  return allocateGlyphBlock(available, available, ::malloc);
#elif defined(ARDUINO_ARCH_CI13XX)
  const size_t available = xPortGetFreeHeapSize();

  return allocateGlyphBlock(available, available, pvPortMalloc);
#elif defined(__arm__) && (defined(ARDUINO_ARCH_SAMD) || defined(ARDUINO_ARCH_STM32))
  // Newlib grows the heap towards the stack. Ignore reusable holes below it.
  const uintptr_t heap = reinterpret_cast<uintptr_t>(::sbrk(0));
  const uintptr_t stack = reinterpret_cast<uintptr_t>(&heap);

  if (!heap || stack <= heap) return {};

  return allocateGlyphBlock(stack - heap, stack - heap, ::malloc);
#else
  return {};
#endif
}

inline void freeGlyphMemory(void *data) {
#if defined(ARDUINO_ARCH_CI13XX)
  vPortFree(data);
#else
  ::free(data);
#endif
}

} } // namespace nice_gfx::platform
