#pragma once

#include "Icon.h"
#include "../Fonts/Outline.h"
#include <string.h>

namespace nice_gfx { namespace detail {

// Two view-box dimensions followed by the same closed contours as a glyph:
// little-endian vertex counts, byte pairs (x, y), then a zero count.
inline bool validIconOutline(const MonoIcon &icon) {
  if (!icon.bitmap || !icon.width || !icon.height || icon.width > 256 ||
      icon.height > 256 || icon.bytes < 12 || icon.bytes > 8192) return false;

  const uint8_t *data = icon.bitmap;
  const int w = outlineByte(data), h = outlineByte(data + 1);
  if (!w || !h) return false;

  uint16_t at = 2;
  while (at + 2 <= icon.bytes) {
    const uint16_t count = outlineWord(data + at);
    at += 2;
    if (!count) return at == icon.bytes;
    if (count < 3 || count > (icon.bytes - at) / 2) return false;
    for (uint16_t i = 0; i < count; ++i, at += 2)
      if (outlineByte(data + at) > w || outlineByte(data + at + 1) > h) return false;
  }
  return false;
}

inline OutlineGrid iconGrid(const MonoIcon &icon) {
  const uint8_t *data = icon.bitmap;
  const int w = outlineByte(data), h = outlineByte(data + 1);
  const bool fitWidth = int32_t(icon.width) * h <= int32_t(icon.height) * w;
  const int px = fitWidth ? icon.width : icon.height, em = fitWidth ? w : h;
  return {px, em, icon.width,
    4 * (int32_t(icon.width) * em - int32_t(w) * px),
    4 * (int32_t(icon.height) * em + int32_t(h) * px)};
}

inline bool decodeIconOutlineRow(const MonoIcon &icon, uint16_t y, uint8_t *out) {
  if (y >= icon.height || !out) return false;
  if (!rasterPathRow<256>(icon.bitmap + 2, iconGrid(icon), y, out, nullptr)) memset(out, 0, (icon.width + 1) / 2);
  return true;
}

// Build the same temporary active-edge index as text for a contiguous tile.
// Motion transforms still need independent, out-of-order row access.
template<class Emit>
inline void iconOutlineRows(const MonoIcon &icon, int first, int last, Emit emit) {
  const OutlineGrid grid = iconGrid(icon);
  const uint8_t *path = icon.bitmap + 2;
  OutlineScan scan;
  const bool indexed = last - first >= 8 && scan.prepare(path, grid, first, last);
  uint8_t row[128];

  for (int y = first; y < last; ++y) {
    if (indexed) scan.advance(y);
    if (!rasterPathRow<256>(path, grid, y, row, indexed ? &scan : nullptr))
      memset(row, 0, (icon.width + 1) / 2);
    emit(y, row);
  }
}

} } // namespace nice_gfx::detail
