#pragma once
#include <esp_heap_caps.h>
#include <stdint.h>
#include <string.h>

// IDF linker bounds for the running application's read-only image. Do not
// retain RAM contents or arbitrary flash mappings that can change or be reused.
extern "C" {
extern const uint8_t _rodata_start[] __attribute__((weak));
extern const uint8_t _rodata_end[] __attribute__((weak));
}

namespace nice_gfx { namespace detail {
class S31FlashImageCache {
 public:
  S31FlashImageCache() = default;
  S31FlashImageCache(const S31FlashImageCache &) = delete;
  S31FlashImageCache &operator=(const S31FlashImageCache &) = delete;
  ~S31FlashImageCache() {
    for (auto &slot : slots_) heap_caps_free(slot.pixels);
  }

  const uint16_t *resolve(const uint16_t *source, size_t pixels) {
    constexpr size_t maxPixels = 480u * 640u;
    if (pixels > maxPixels) return source;
    const size_t bytes = pixels * sizeof(uint16_t);
    const uintptr_t p = reinterpret_cast<uintptr_t>(source);
    const uintptr_t first = reinterpret_cast<uintptr_t>(_rodata_start);
    const uintptr_t end = reinterpret_cast<uintptr_t>(_rodata_end);
    if (!first || p < first || p >= end || bytes > end-p) return source;
    for (unsigned i = 0; i < 2; ++i) {
      auto &slot = slots_[i];
      if (slot.source != source || slot.bytes != bytes) continue;
      next_ = 1-i;
      if (!slot.pixels) {
        slot.pixels = static_cast<uint16_t *>(heap_caps_aligned_alloc(64, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!slot.pixels) return source;
        memcpy(slot.pixels, source, bytes);
      }
      return slot.pixels;
    }
    // First use goes directly to the panel. Sequential one-shot images
    // should neither allocate PSRAM nor take a second trip through memory.
    auto &slot = slots_[next_];
    heap_caps_free(slot.pixels);
    slot.source = source;
    slot.bytes = bytes;
    slot.pixels = nullptr;
    next_ = 1-next_;
    return source;
  }

 private:
  struct Slot { const uint16_t *source = nullptr; size_t bytes = 0; uint16_t *pixels = nullptr; };
  Slot slots_[2];
  unsigned next_ = 0;
};
}}
