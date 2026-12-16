#pragma once
#include <stdint.h>
#include "Outline.h"
#define NICE_GFX_MONO_FALLBACK_VERSION 1
#define NICE_GFX_MONO_COVERAGE_VERSION 1
#define NICE_GFX_MONO_ASCII_ADVANCE_VERSION 1
#define NICE_GFX_MONO_ADVANCES_VERSION 1
#define NICE_GFX_MONO_ASCII_METRICS_VERSION 1

namespace nice_gfx {
// Constant descriptor; bitmap and sorted Unicode index are stored in Flash.
// Descriptors supplied to setFont() must outlive the display's use of them.
enum MonoAdvanceFlags : uint8_t { MonoCompactPunctuation = 1, MonoHalfAscii = 2 };
struct MonoAsciiMetric { uint8_t advance; int8_t offset; };

struct MonoFont {
  const uint8_t *bitmap;
  const uint16_t *codepoints; // nullptr for contiguous printable ASCII
  uint16_t count;
  uint8_t width, height, baseline;
  // Optional one-level fallback. Missing glyphs retain the primary line height
  // and use a square advance; existing six-field descriptors remain valid.
  const MonoFont *fallback;
  // Zero (including omitted fields) and 1 retain the original 1bpp rows.
  // 4 stores row-aligned coverage, 0..15, with the left pixel in the high nibble.
  uint8_t bitsPerPixel;
  uint8_t compactPunctuation = 0; // MonoAdvanceFlags; field layout and legacy 0/1 values are unchanged
  const uint8_t *advances = nullptr; // Optional advance per glyph, in codepoint-index order.
  int8_t xOffset = 0;
  const MonoAsciiMetric *asciiMetrics = nullptr; // Printable ASCII, indexed by codepoint - 32.

  // A size descriptor shares its outline data with every other size.
  // Keeping the rasterizer behind this pointer lets bitmap-only builds omit it.
  decltype(&detail::outlineRow) outline = nullptr;
  decltype(&detail::outlineRows) outlineRows = nullptr;
};

inline MonoFont makeOutlineFont(const uint8_t *data, uint8_t px) {
  MonoFont result{};

  if (!data || px < 8 || px > 64 || !detail::outlineByte(data + 2) ||
      detail::outlineWidth(data, px) > 96) return result;

  result.bitmap = data;
  result.count = detail::outlineWord(data);
  result.width = result.baseline = px;
  result.height = uint8_t(detail::outlineHeight(px));
  result.bitsPerPixel = 4;
  result.outline = detail::outlineRow;
#if NICE_GFX_OUTLINE_BATCH == 4 && !defined(__AVR__)
  result.outlineRows = detail::outlineRows;
#endif

  return result;
}

namespace detail {
const uint8_t *monoGlyph(const MonoFont &font, uint16_t codepoint);
const uint8_t *monoGlyphExact(const MonoFont &font, uint16_t codepoint);
const MonoFont *monoFallback(const MonoFont &font, uint16_t codepoint);

uint8_t monoAdvance(const MonoFont &font, uint16_t codepoint);
uint8_t monoTextInkTop(const MonoFont &font, const char *text, int32_t width, uint8_t scale);

struct MonoTextInk { uint8_t top, height; };

MonoTextInk monoTextInkBounds(const MonoFont &font, const char *text);

inline uint16_t monoStride(const MonoFont &font) {
  return font.bitsPerPixel == 4 ? (font.width + 1) / 2 : (font.width + 7) / 8;
}

inline MonoFont withMonoFallback(const MonoFont *font, const MonoFont *fallback) {
  MonoFont result = *font; result.fallback = fallback; return result;
}
} // namespace detail
} // namespace nice_gfx
