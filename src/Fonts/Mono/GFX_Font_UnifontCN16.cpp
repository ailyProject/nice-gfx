#include "../UnifontCN16.h"
#include "../GfxMonoCN16.h"
#if !defined(__AVR__)
#include "../FontStorage.h"
#if defined(NICE_GFX_S31_PACKED_UNIFONT) && NICE_GFX_S31_PACKED_UNIFONT
#include <sdkconfig.h>
#if !defined(CONFIG_IDF_TARGET_ESP32S31)
#error "NICE_GFX_S31_PACKED_UNIFONT requires the ESP32-S31 ROM inflater."
#endif
#include <esp_heap_caps.h>
#include <miniz.h>
namespace nice_gfx { namespace fonts {
namespace {
#include "UnifontCNPacked.inc"
}
MonoFont UnifontCN16 = { nullptr, nullptr, packedUnifontGlyphCount, 16, 16, 14 };
MonoFont GfxMonoCN16 = { nullptr, nullptr, packedUnifontGlyphCount, 16, 16, 14, nullptr, 1, MonoHalfAscii };

bool prepareUnifontCN16() {
  if (UnifontCN16.bitmap) return true;
  auto *bytes = static_cast<uint8_t *>(heap_caps_malloc(packedUnifontOutputBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!bytes) return false;
  const auto release = [&]() { heap_caps_free(bytes); return false; };
  if (tinfl_decompress_mem_to_mem(bytes, packedUnifontOutputBytes, packedUnifontData,
      sizeof(packedUnifontData), TINFL_FLAG_PARSE_ZLIB_HEADER) != packedUnifontOutputBytes) return release();

  auto *codepoints = reinterpret_cast<uint16_t *>(bytes + packedUnifontBitmapBytes);
  const uint8_t *cursor = bytes + packedUnifontIndexOffset;
  const uint8_t *end = bytes + packedUnifontOutputBytes;
  uint32_t point = 0;
  for (size_t i = 0; i < packedUnifontGlyphCount; ++i) {
    uint32_t delta = 0;
    for (unsigned shift = 0; ; shift += 7) {
      if (cursor == end || shift > 14) return release();
      const uint8_t token = *cursor++;
      delta |= uint32_t(token & 0x7f) << shift;
      if (!(token & 0x80)) break;
    }
    point += delta;
    if (!delta || point > UINT16_MAX || reinterpret_cast<const uint8_t *>(codepoints + i + 1) > cursor) return release();
    codepoints[i] = uint16_t(point);
  }
  if (cursor != end) return release();
  UnifontCN16.bitmap = GfxMonoCN16.bitmap = bytes;
  UnifontCN16.codepoints = GfxMonoCN16.codepoints = codepoints;
  return true;
}
} }
#else
namespace nice_gfx { namespace fonts {
#include "UnifontCN.inc"
// Both descriptors share one constant bitmap/index, with no dynamic initializer.
const MonoFont GfxMonoCN16 = { unifontCNBitmap, unifontCNCodepoints, 7540, 16, 16, 14, nullptr, 1, MonoHalfAscii };
} }
#endif
#endif
