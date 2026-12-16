#pragma once

#include <stdint.h>
#if defined(__AVR__)
#include <avr/pgmspace.h>
#endif

#define NICE_GFX_OUTLINE_FONT_VERSION 1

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

inline uint8_t outlineAdvance(const uint8_t *font, const uint8_t *entry, uint8_t px) {
  const int em = outlineByte(font + 2);
  return uint8_t((int(outlineByte(entry + 2)) * px + em / 2) / em);
}

inline int outlineLeft(const uint8_t *font, int px) {
  const int em = outlineByte(font + 2);
  return -(outlineByte(font + 3) * px + em - 1) / em;
}

inline int outlineWidth(const uint8_t *font, int px) {
  const int em = outlineByte(font + 2);
  return ((255 - outlineByte(font + 3)) * px + em - 1) / em - outlineLeft(font, px);
}

inline int outlineHeight(int px) { return px + (px * 3 + 9) / 10; }

// Traverse the path once for each batch of vertical subsamples.
#ifndef NICE_GFX_OUTLINE_BATCH
#define NICE_GFX_OUTLINE_BATCH 4
#endif
static_assert(NICE_GFX_OUTLINE_BATCH == 1 || NICE_GFX_OUTLINE_BATCH == 2 ||
              NICE_GFX_OUTLINE_BATCH == 4, "Outline batch must be 1, 2 or 4");

inline bool outlineRow(const uint8_t *font, const uint8_t *entry, int px, int y, uint8_t *packed) {
  const int em = outlineByte(font + 2);
  const int xo = outlineByte(font + 3), yo = outlineByte(font + 4);
  const int width = outlineWidth(font, px), left = outlineLeft(font, px);
  const uint32_t offset = outlineWord(entry + 3) | (uint32_t(outlineByte(entry + 5)) << 16);
  const uint8_t *path = font + 5 + uint32_t(outlineWord(font)) * 6 + offset;
  uint8_t row[96] = {};

  for (int group = 0; group < 4; group += NICE_GFX_OUTLINE_BATCH) {
    // Pack subpixel x and winding direction in one word.
    uint16_t hits[NICE_GFX_OUTLINE_BATCH][32];
    int counts[NICE_GFX_OUTLINE_BATCH] = {};

    const int32_t top = int32_t(yo) * px * 8 - int32_t((y - px) * 8 + group * 2 + 1) * em;
    const int32_t bottom = top - (NICE_GFX_OUTLINE_BATCH - 1) * 2 * em;
    for (const uint8_t *p = path; outlineWord(p); ) {
      const int n = outlineWord(p);
      p += 2;
      const uint8_t *last = p + 2 * (n - 1);
      for (int i = 0; i < n; ++i, last = p, p += 2) {
        const int32_t a = int32_t(outlineByte(last + 1)) * px * 8;
        const int32_t b = int32_t(outlineByte(p + 1)) * px * 8;
        if ((a > top && b > top) || (a <= bottom && b <= bottom) || a == b) continue;

        const int x0 = outlineByte(last);
        for (int sy = 0; sy < NICE_GFX_OUTLINE_BATCH; ++sy) {
          const int32_t v = top - sy * 2 * em;
          if ((a > v) == (b > v)) continue;
          if (counts[sy] == 32) return false;

          const int32_t x8 = int32_t(x0 - xo) * px * 8 +
              (outlineByte(p) - x0) * (v - a) / (int(outlineByte(p + 1)) - outlineByte(last + 1));
          int x = int((x8 - left * em * 8 + em - 1) / (2 * em));
          if (x < 0) x = 0;
          if (x > width * 4) x = width * 4;

          auto *h = hits[sy];
          int j = counts[sy]++;
          while (j && (h[j - 1] >> 1) > x) {
            h[j] = h[j - 1];
            --j;
          }
          h[j] = uint16_t(2 * x + (b > a));
        }
      }
    }

    for (int sy = 0; sy < NICE_GFX_OUTLINE_BATCH; ++sy) {
      int winding = 0;
      auto *h = hits[sy];
      for (int i = 0; i + 1 < counts[sy]; ++i) {
        winding += (h[i] & 1) ? 1 : -1;
        if (winding)
          for (int x = h[i] >> 1; x < (h[i + 1] >> 1); ++x) ++row[x >> 2];
      }
    }
  }

  bool visible = false;
  for (int x = 0; x < width; x += 2) {
    const int high = (row[x] * 15 + 8) / 16;
    const int low = x + 1 < width ? (row[x + 1] * 15 + 8) / 16 : 0;
    packed[x / 2] = uint8_t((high << 4) | low);
    visible |= (high | low) != 0;
  }
  return visible;
}

} // namespace detail
} // namespace nice_gfx
