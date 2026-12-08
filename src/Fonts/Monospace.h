#pragma once
#include <stdint.h>
#include "../Core/PinyinConfig.h"
#define NICE_GFX_MONO_FALLBACK_VERSION 1
#define NICE_GFX_MONO_COVERAGE_VERSION 1
#define NICE_GFX_MONO_ASCII_ADVANCE_VERSION 1
#define NICE_GFX_MONO_RANK_INDEX_VERSION 1
#define NICE_GFX_MONO_FITTED_FALLBACK_VERSION 1

namespace nice_gfx {
// Constant descriptor; bitmap and sorted Unicode index are stored in Flash.
// Descriptors supplied to setFont() must outlive the display's use of them.
enum MonoAdvanceFlags : uint8_t { MonoCompactPunctuation = 1, MonoHalfAscii = 2, MonoRankIndex = 4, MonoFittedFallback = 8, MonoTwoThirdsAscii = 16 };
struct MonoFont {
  const uint8_t *bitmap;
  const uint16_t *codepoints; // nullptr for printable ASCII, or a page rank index with MonoRankIndex
  uint16_t count;
  uint8_t width, height, baseline;
  // Optional one-level fallback. Missing glyphs retain the primary line height
  // and use a square advance.
  const MonoFont *fallback;
  // Zero (including omitted fields) and 1 use 1bpp rows.
  // 4 stores row-aligned coverage, 0..15, with the left pixel in the high nibble.
  uint8_t bitsPerPixel;
  uint8_t compactPunctuation = 0; // MonoAdvanceFlags; zero uses fixed advance and a sorted index.
#if __cplusplus < 201402L
  // C++11 does not treat a type with a default member initializer as an aggregate.
  MonoFont() = default;
  constexpr MonoFont(const uint8_t *pixels, const uint16_t *index, uint16_t size,
                     uint8_t w, uint8_t h, uint8_t base, const MonoFont *next = nullptr,
                     uint8_t depth = 0, uint8_t flags = 0)
      : bitmap(pixels), codepoints(index), count(size), width(w), height(h), baseline(base),
        fallback(next), bitsPerPixel(depth), compactPunctuation(flags) {}
#endif
};
namespace detail {
inline uint8_t monoCellWidth(const MonoFont &font, uint16_t cp) {
  if (cp >= 32 && cp <= 126) {
    if (font.compactPunctuation & MonoTwoThirdsAscii) return (2 * font.width + 1) / 3;
    if (font.compactPunctuation & MonoHalfAscii) return font.width < 2 ? 1 : font.width / 2;
  }
  return font.width;
}
const uint8_t *monoGlyph(const MonoFont &font, uint16_t codepoint);
const uint8_t *monoGlyphExact(const MonoFont &font, uint16_t codepoint);
const MonoFont *monoFallback(const MonoFont &font, uint16_t codepoint);
uint8_t monoAdvance(const MonoFont &font, uint16_t codepoint);
bool validMonoRankIndex(const MonoFont &font);
uint32_t monoIndexBytes(const MonoFont &font);
inline uint16_t monoStride(const MonoFont &font) {
  return font.bitsPerPixel == 4 ? (font.width + 1) / 2 : (font.width + 7) / 8;
}
inline uint8_t monoFallbackCell(const MonoFont &font) {
  return (font.compactPunctuation & MonoFittedFallback) && font.width < font.height ? font.width : font.height;
}
inline MonoFont withMonoFallback(const MonoFont *font, const MonoFont *fallback, uint8_t flags=0) {
  MonoFont result = *font;
  result.fallback = fallback;
  result.compactPunctuation |= flags;
  return result;
}

} // namespace detail
} // namespace nice_gfx
