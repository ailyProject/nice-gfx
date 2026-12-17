#pragma once

#include "../Compiled.h"
#include "../../Fonts/Monospace.h"
#include <algorithm>
#include <cstring>

namespace nice_gfx { namespace htmlui { namespace detail {

// A single-line replacement can keep its alignment and all unchanged glyphs
// only while corresponding advances agree. Bounds include the old ink too.
template<class NextCode>
bool textDamage(const Style &style, Rect box, const char *before, const char *after, Rect &area, NextCode nextCode) {
  const MonoFont &font = *style.font;
  const int scale = style.fontSize, px = font.width;
  const int em = nice_gfx::detail::outlineByte(font.bitmap + 2);
  const int xOrigin = nice_gfx::detail::outlineByte(font.bitmap + 3);
  const int baseline = em + nice_gfx::detail::outlineByte(font.bitmap + 4);
  int width = 0;
  int left = box.width, right = 0, top = box.height, bottom = 0;

  auto include = [&](const uint8_t *entry) {
    const nice_gfx::detail::OutlineBounds ink(font.bitmap, entry);
    if (ink.empty()) return;

    const auto low = [&](int units) { return (units * px - (units < 0 ? em - 1 : 0)) / em; };
    const auto high = [&](int units) { return -low(-units); };

    left = std::min(left, width + low(ink.x0 - xOrigin) * scale);
    right = std::max(right, width + high(ink.x1 - xOrigin) * scale);
    top = std::min(top, low(baseline - ink.y1) * scale);
    bottom = std::max(bottom, high(baseline - ink.y0) * scale);
  };

  const size_t oldSize = std::strlen(before), newSize = std::strlen(after);
  size_t i = 0, j = 0;

  while (i < oldSize && j < newSize) {
    const uint16_t a = nextCode(before, i, oldSize), b = nextCode(after, j, newSize);
    if (a < 32 || a == 127 || b < 32 || b == 127) return false;
    // A fallback uses a different path pool and coordinate system.
    if (font.fallback && (a > 126 || b > 126)) return false;

    const uint8_t *prior = nice_gfx::detail::monoGlyph(font, a);
    if (!prior) return false;
    const int advance = nice_gfx::detail::outlineAdvance(font.bitmap, prior, px, scale);

    if (a != b) {
      const uint8_t *next = nice_gfx::detail::monoGlyph(font, b);
      if (!next || advance != nice_gfx::detail::outlineAdvance(font.bitmap, next, px, scale)) return false;
      include(prior);
      include(next);
    }

    width += advance * scale;
    if (width > box.width) return false;
  }

  if (i != oldSize || j != newSize || right <= left || bottom <= top) return false;

  const int offset = style.textAlign == 1 ? (box.width - width) / 2 : style.textAlign == 2 ? box.width - width : 0;
  area = {box.x + offset + left, box.y + top, right - left, bottom - top};
  return true;
}

} } } // namespace nice_gfx::htmlui::detail
