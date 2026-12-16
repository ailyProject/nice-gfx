#pragma once

#include "Monospace.h"
#include <stddef.h>
#include <string.h>

#ifndef NICE_GFX_AUTO_GLYPH_CACHE
#define NICE_GFX_AUTO_GLYPH_CACHE 0
#endif

namespace nice_gfx {

// The caller owns this object and its byte buffer. Each record includes its
// key and tightly cropped A4 rows. Records are evicted in insertion order.
class OutlineGlyphCache {
 public:
  struct Mask {
    const uint8_t *data = nullptr;
    uint8_t xByte = 0, top = 0, pitch = 0, rows = 0;
  };

  OutlineGlyphCache(uint8_t *buffer, size_t bytes)
      : buffer_(buffer), capacity_(buffer ? bytes : 0), lookup_(&lookup) {}
  OutlineGlyphCache(const OutlineGlyphCache &) = delete;
  OutlineGlyphCache &operator=(const OutlineGlyphCache &) = delete;

  void clear() { used_ = 0; hits_ = misses_ = 0; }
  size_t usedBytes() const { return used_; }
  size_t capacity() const { return capacity_; }
  uint32_t hits() const { return hits_; }
  uint32_t misses() const { return misses_; }

  // A function pointer keeps the cache builder out of uncached firmware.
  Mask resolve(const MonoFont &font, const uint8_t *entry) {
    return lookup_(*this, font, entry);
  }

 private:
  struct Record {
    const uint8_t *font;
    const uint8_t *entry;
    uint8_t px, xByte, top, pitch, rows;

    size_t size() const { return sizeof(Record) + size_t(pitch) * rows; }

    Mask view(const uint8_t *address) const {
      return {address + sizeof(Record), xByte, top, pitch, rows};
    }
  };

  // Integer extrema of polygon edges bound every covered subpixel.
  static Record bounds(const MonoFont &font, const uint8_t *entry) {
    using namespace detail;
    const uint8_t *base = font.bitmap;
    const uint32_t offset = outlineWord(entry + 3) | (uint32_t(outlineByte(entry + 5)) << 16);
    const uint8_t *p = base + 5 + uint32_t(outlineWord(base)) * 6 + offset;
    int x0 = 255, y0 = 255, x1 = 0, y1 = 0;

    while (const uint16_t count = outlineWord(p)) {
      p += 2;
      for (uint16_t i = 0; i < count; ++i, p += 2) {
        int x = outlineByte(p), y = outlineByte(p + 1);
        if (x < x0) x0 = x;
        if (y < y0) y0 = y;
        if (x > x1) x1 = x;
        if (y > y1) y1 = y;
      }
    }

    Record r{base, entry, font.width, 0, 0, 0, 0};
    if (x0 >= x1 || y0 >= y1) return r;

    const int px = font.width, em = outlineByte(base + 2);
    const int left = outlineLeft(base, px), xo = outlineByte(base + 3);
    const int baseline = em + outlineByte(base + 4);
    const int top = (baseline - y1) * px / em;
    const int bottom = ((baseline - y0) * px + em - 1) / em;
    if (bottom <= 0 || top >= font.height) return r;

    r.xByte = uint8_t(((x0 - xo) * px - left * em) / (2 * em));
    r.pitch = uint8_t(((x1 - xo) * px - left * em + 2 * em - 1) / (2 * em) - r.xByte);
    r.top = uint8_t(top > 0 ? top : 0);
    r.rows = uint8_t((bottom < font.height ? bottom : font.height) - r.top);
    return r;
  }

  static Mask lookup(OutlineGlyphCache &cache, const MonoFont &font, const uint8_t *entry) {
    uint8_t *buffer = cache.buffer_;
    Record record;
    for (size_t at = 0; at < cache.used_; at += record.size()) {
      memcpy(&record, buffer + at, sizeof(record));
      if (record.font == font.bitmap && record.entry == entry && record.px == font.width) {
        ++cache.hits_;
        return record.view(buffer + at);
      }
    }

    ++cache.misses_;
    const Record next = bounds(font, entry);
    if (next.size() > cache.capacity_) return {};

    const size_t available = cache.capacity_ - next.size();
    if (cache.used_ > available) {
      size_t drop = 0;
      do {
        memcpy(&record, buffer + drop, sizeof(record));
        drop += record.size();
      } while (cache.used_ - drop > available);
      cache.used_ -= drop;
      memmove(buffer, buffer + drop, cache.used_);
    }

    uint8_t *at = buffer + cache.used_;
    memcpy(at, &next, sizeof(next));
    uint8_t *pixels = at + sizeof(next);
    uint8_t row[48];
    for (int y = next.top; y < next.top + next.rows; ++y) {
      if (font.outline(font.bitmap, entry, font.width, y, row))
        memcpy(pixels, row + next.xByte, next.pitch);
      else
        memset(pixels, 0, next.pitch);
      pixels += next.pitch;
    }

    cache.used_ += next.size();
    return next.view(at);
  }

  uint8_t *buffer_;
  size_t capacity_, used_ = 0;
  uint32_t hits_ = 0, misses_ = 0;
  decltype(&lookup) lookup_;
};

} // namespace nice_gfx
