#pragma once

#include <stdint.h>
#include "../Core/BuildConfig.h"
#if defined(__AVR__)
#include <avr/pgmspace.h>
#endif

#define NICE_GFX_OUTLINE_FONT_VERSION 3

namespace nice_gfx {
namespace detail {

// Generated font: count, units/em, origin X/Y, then sorted 6-byte entries
// (BMP code, advance, 24-bit path offset). All integers are little endian.
inline uint8_t outlineByte(const uint8_t *p) {
#if defined(__AVR__)
  return pgm_read_byte(p);
#else
  return *p;
#endif
}

inline uint16_t outlineWord(const uint8_t *p) {
  return uint16_t(outlineByte(p)) | (uint16_t(outlineByte(p + 1)) << 8);
}

inline const uint8_t *outlineEntry(const uint8_t *font, uint16_t code) {
  uint16_t lo = 0, hi = outlineWord(font);
  while (lo < hi) {
    const uint16_t mid = lo + (hi - lo) / 2;
    const uint8_t *entry = font + 5 + uint32_t(mid) * 6;
    const uint16_t current = outlineWord(entry);
    if (current == code) return entry;
    if (current < code) lo = mid + 1;
    else hi = mid;
  }
  return nullptr;
}

inline uint8_t outlineAdvance(const uint8_t *font, const uint8_t *entry, uint8_t px, uint8_t scale) {
  // An enlarged logical glyph is already scaled by its caller. Only a
  // high-density outline needs its advance rounded in logical pixels first.
  const int ratio = scale > 1 ? 1 : NICE_GFX_PIXEL_RATIO;
  const int em = outlineByte(font + 2);
  const int logical = px / ratio;

  return uint8_t(((int(outlineByte(entry + 2)) * logical + em / 2) / em) * ratio);
}

inline int outlineLeft(const uint8_t *font, int px) {
  const int em = outlineByte(font + 2);
  return -(outlineByte(font + 3) * px + em - 1) / em;
}

inline int outlineWidth(const uint8_t *font, int px) {
  const int em = outlineByte(font + 2);
  return ((255 - outlineByte(font + 3)) * px + em - 1) / em - outlineLeft(font, px);
}

constexpr int outlineHeight(int px) { return px + (px * 3 + 9) / 10; }

constexpr int maxOutlineSize = 120;
constexpr int maxOutlineWidth = 160; // Includes left and right overhangs.
constexpr int outlineRowBytes = (maxOutlineWidth + 1) / 2;

inline bool validOutlineSize(const uint8_t *font, int px) {
  // The 4x6 bitmap font needs a 4px fallback. Authored outlines start at 8px.
  return px >= 4 && px <= maxOutlineSize && outlineByte(font + 2) && outlineWidth(font, px) <= maxOutlineWidth;
}

// Traverse the path once for each batch of vertical subsamples.
#ifndef NICE_GFX_OUTLINE_BATCH
#define NICE_GFX_OUTLINE_BATCH 4
#endif
static_assert(NICE_GFX_OUTLINE_BATCH == 1 || NICE_GFX_OUTLINE_BATCH == 2 ||
              NICE_GFX_OUTLINE_BATCH == 4, "Outline batch must be 1, 2 or 4");

inline const uint8_t *outlinePath(const uint8_t *font, const uint8_t *entry) {
  const uint32_t offset = outlineWord(entry + 3) | (uint32_t(outlineByte(entry + 5)) << 16);
  return font + 5 + uint32_t(outlineWord(font)) * 6 + offset;
}

// Bounds are in the original em grid. The same data is useful for damage
// tracking and for proving that all ink fits an opaque panel window.
struct OutlineBounds {
  int x0 = 255, y0 = 255, x1 = 0, y1 = 0;

  OutlineBounds(const uint8_t *font, const uint8_t *entry) {
    const uint8_t *p = outlinePath(font, entry);

    while (const uint16_t count = outlineWord(p)) {
      p += 2;
      for (uint16_t i = 0; i < count; ++i, p += 2) {
        const int x = outlineByte(p), y = outlineByte(p + 1);
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
    }
  }

  bool empty() const { return x0 >= x1 || y0 >= y1; }
};

// Origin is measured in eighths of a pixel times em. A font uses a
// baseline, while a fitted icon centers its view box on the same grid.
struct OutlineGrid {
  int px, em, width;
  int32_t originX, originY;
};

// Temporary index for one visible run of scanlines. Store vertex offsets
// instead of pointers. Oversized or fragmented paths use the original walker.
struct OutlineScan {
  struct Edge { uint8_t from, to, next, end; };
  static constexpr uint8_t none = 255;
  Edge edges[128];
  uint8_t heads[outlineHeight(maxOutlineSize)], active = none;

  bool prepare(const uint8_t *path, const OutlineGrid &grid, int first, int last) {
    const int em = grid.em, px = grid.px;
    if (last > int(sizeof(heads))) return false;
    int used = 0;
    for (int y = first; y < last; ++y) heads[y] = none;

    for (const uint8_t *p = path; outlineWord(p); ) {
      const int count = outlineWord(p);
      p += 2;
      if ((p - path) / 2 + count > 256) return false;
      const uint8_t *prev = p + 2 * (count - 1);

      for (int i = 0; i < count; ++i, prev = p, p += 2) {
        const int a = outlineByte(prev + 1), b = outlineByte(p + 1);
        if (a == b) continue;

        // First and last rows whose four subpixel samples can cross this edge.
        const int32_t top = grid.originY - int32_t(a > b ? a : b) * px * 8;
        const int32_t bottom = grid.originY - int32_t(a < b ? a : b) * px * 8;
        if (bottom <= first * 8 * em || top >= last * 8 * em) continue;

        const int begin = top <= first * 8 * em ? first : (top + em) / (8 * em);
        const int end = (bottom - em) / (8 * em);
        if (begin >= last || end < begin) continue;
        if (used == 128) return false;

        edges[used] = {uint8_t((prev - path) / 2), uint8_t((p - path) / 2), heads[begin], uint8_t(end)};
        heads[begin] = uint8_t(used++);
      }
    }
    return true;
  }

  void advance(int y) {
    uint8_t *link = &active;
    while (*link != none) {
      Edge &e = edges[*link];
      if (e.end < y) *link = e.next;
      else link = &e.next;
    }
    *link = heads[y];
  }
};

template<int capacity>
inline bool rasterPathRow(const uint8_t *path, const OutlineGrid &grid, int y,
                          uint8_t *packed, const OutlineScan *scan) {
  const int em = grid.em, px = grid.px, width = grid.width;
  uint8_t row[capacity] = {};

  for (int group = 0; group < 4; group += NICE_GFX_OUTLINE_BATCH) {
    // Pack subpixel x and winding direction in one word.
    uint16_t hits[NICE_GFX_OUTLINE_BATCH][32];
    int counts[NICE_GFX_OUTLINE_BATCH] = {};

    const int32_t top = grid.originY - int32_t(y * 8 + group * 2 + 1) * em;
    const int32_t bottom = top - (NICE_GFX_OUTLINE_BATCH - 1) * 2 * em;

    const auto intersect = [&](const uint8_t *last, const uint8_t *p) {
      const int32_t a = int32_t(outlineByte(last + 1)) * px * 8;
      const int32_t b = int32_t(outlineByte(p + 1)) * px * 8;
      if ((a > top && b > top) || (a <= bottom && b <= bottom) || a == b) return true;

      const int x0 = outlineByte(last);
      for (int sy = 0; sy < NICE_GFX_OUTLINE_BATCH; ++sy) {
        const int32_t v = top - sy * 2 * em;
        if ((a > v) == (b > v)) continue;
        if (counts[sy] == 32) return false;

        const int32_t x8 = grid.originX + int32_t(x0) * px * 8 +
            (outlineByte(p) - x0) * (v - a) / (int(outlineByte(p + 1)) - outlineByte(last + 1));
        // Quantize intersections, not whole pixels. Four scanlines each
        // contribute 0..16 horizontal units, resolved once to an A4 mask.
        int x = int((x8 * 2 + em / 2) / em);
        if (x < 0) x = 0;
        if (x > width * 16) x = width * 16;

        auto *h = hits[sy];
        int j = counts[sy]++;
        while (j && (h[j - 1] >> 1) > x) {
          h[j] = h[j - 1];
          --j;
        }
        h[j] = uint16_t(2 * x + (b > a));
      }
      return true;
    };

    if (scan) {
      for (uint8_t i = scan->active; i != OutlineScan::none; i = scan->edges[i].next) {
        const OutlineScan::Edge &edge = scan->edges[i];
        if (!intersect(path + 2 * edge.from, path + 2 * edge.to)) return false;
      }
    } else {
      for (const uint8_t *p = path; outlineWord(p); ) {
        const int n = outlineWord(p);
        p += 2;
        const uint8_t *last = p + 2 * (n - 1);
        for (int i = 0; i < n; ++i, last = p, p += 2)
          if (!intersect(last, p)) return false;
      }
    }

    for (int sy = 0; sy < NICE_GFX_OUTLINE_BATCH; ++sy) {
      int winding = 0;
      auto *h = hits[sy];
      for (int i = 0; i + 1 < counts[sy]; ++i) {
        winding += (h[i] & 1) ? 1 : -1;
        if (!winding) continue;

        const int end = h[i + 1] >> 1;
        for (int x = h[i] >> 1; x < end; ) {
          const int next = end < (x | 15) + 1 ? end : (x | 15) + 1;
          row[x >> 4] += uint8_t(next - x);
          x = next;
        }
      }
    }
  }

  bool visible = false;
  for (int x = 0; x < width; x += 2) {
    const int high = (row[x] * 15 + 32) / 64;
    const int low = x + 1 < width ? (row[x + 1] * 15 + 32) / 64 : 0;
    packed[x / 2] = uint8_t((high << 4) | low);
    visible |= (high | low) != 0;
  }
  return visible;
}

inline OutlineGrid glyphGrid(const uint8_t *font, int px) {
  const int em = outlineByte(font + 2);
  const int xo = outlineByte(font + 3), yo = outlineByte(font + 4);
  const int left = outlineLeft(font, px);
  return {px, em, outlineWidth(font, px),
    -8 * (int32_t(xo) * px + int32_t(left) * em), 8 * int32_t(em + yo) * px};
}

inline bool outlineRow(const uint8_t *font, const uint8_t *entry, int px, int y, uint8_t *packed) {
  return rasterPathRow<maxOutlineWidth>(outlinePath(font, entry), glyphGrid(font, px), y, packed, nullptr);
}

using OutlineSink = void (*)(void *, int, const uint8_t *);

// Keep this scratch space out of the regular bitmap, small glyph and
// narrow-tile paths. There is no persistent allocation or glyph caching.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
inline void outlineRows(const uint8_t *font, const uint8_t *entry, int px, int first, int last,
                        OutlineSink sink, void *context) {
  const uint8_t *path = outlinePath(font, entry);
  const OutlineGrid grid = glyphGrid(font, px);
  OutlineScan scan;
  const bool indexed = scan.prepare(path, grid, first, last);
  uint8_t row[outlineRowBytes];

  for (int y = first; y < last; ++y) {
    if (indexed) scan.advance(y);
    const bool ink = rasterPathRow<maxOutlineWidth>(path, grid, y, row, indexed ? &scan : nullptr);
    sink(context, y, ink ? row : nullptr);
  }
}

} // namespace detail
} // namespace nice_gfx
