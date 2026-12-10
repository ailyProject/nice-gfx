#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <esp_heap_caps.h>
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4)
#include <esp_memory_utils.h>
#endif
namespace nice_gfx { namespace platform {
inline void *allocateUiControl(size_t bytes) { return heap_caps_malloc(bytes,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT); }
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4)
inline bool isFlashMapped(const void *p) { return esp_ptr_in_drom(p); }
inline bool isInternalMemory(const void *p) { return esp_ptr_internal(p); }
#endif
inline void *allocateUiNativeStage(size_t bytes) {
  return heap_caps_aligned_alloc(64,bytes,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA|MALLOC_CAP_8BIT);
}
inline void freeUiNativeStage(void *p) { heap_caps_free(p); }
inline void *allocateUiTile(size_t pixels) {
  return heap_caps_calloc(pixels, sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
}
inline void *allocateUiMetadata(size_t bytes,size_t reserve) {
  const uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
  const size_t available=heap_caps_get_free_size(caps);
  if(bytes>available||reserve>available-bytes)return nullptr;
  return heap_caps_malloc(bytes,caps);
}
inline void *allocateRetained(size_t bytes) {
  void *memory = nullptr;
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32S31)
  if (bytes >= 1024) memory = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
  return memory ? memory : ::malloc(bytes);
}
inline void freeUiMemory(void *memory) { heap_caps_free(memory); }
constexpr bool retainedMemoryPreferred() {
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32S31)
  return true;
#else
  return false;
#endif
}
} }
