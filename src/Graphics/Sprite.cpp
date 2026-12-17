#include "Sprite.h"
#include "Raster.h"
#include "WordFill16.h"
#include "../Platform/ESP32/Acceleration/Rgb565P4Memory.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#if defined(ESP32) || NICE_GFX_NATIVE_IDF
#include <esp_heap_caps.h>
#endif

namespace {

// Allocation and import both need a representable byte offset for every row.
size_t imagePitch(int32_t w, int32_t h, unsigned bits) {
  if (w <= 0 || h <= 0) return 0;
  const uint64_t stride = (uint64_t(w) * bits + 7) / 8;
  return stride * uint32_t(h) <= SIZE_MAX ? size_t(stride) : 0;
}

uint8_t *reservePages(size_t bytes, bool external) {
  if (external && nice_gfx::platform::psramFound())
    return static_cast<uint8_t *>(nice_gfx::platform::callocPsram(bytes));
#if defined(ESP32) || NICE_GFX_NATIVE_IDF
  // With external malloc enabled, even a normal calloc can return PSRAM.
  if (!external)
    return static_cast<uint8_t *>(heap_caps_calloc(1, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
#endif
  return static_cast<uint8_t *>(calloc(1, bytes));
}

using nice_gfx::wireWord;

// Contiguous destinations are one span, including full-width rectangles.
// The P4 helper checks the calling context and validates its kernel before use.
inline void fillSpan16(uint16_t *dst, size_t pixels, uint16_t word) {
  if (pixels >= 32) {
    if (nice_gfx::platform::rgb565_p4_memory::fill(dst, pixels, word)) return;
#if defined(ARDUINO_ARCH_ESP32) || NICE_GFX_NATIVE_IDF
    if (nice_gfx::detail::fillWordRect16(dst, pixels, pixels, 1, pixels, word)) return;
#endif
  }
  while (pixels--) *dst++ = word;
}

uint8_t readIndex(uint8_t byte, size_t x, unsigned bits) {
  return bits == 8 ? byte : bits == 4 ? (x & 1 ? byte & 15 : byte >> 4)
                                     : (byte >> (7 - (x & 7))) & 1;
}

void mergeBits(uint8_t &byte, uint8_t mask, uint8_t pattern) {
  byte ^= (byte ^ pattern) & mask;
}

// A packed copy touches each destination byte once. When bits are misaligned
// each output byte straddles two input bytes. Traverse from the safe end so
// the same routine also handles in-place scrolling by a single pixel.
void copyPacked(uint8_t *to, int32_t x, const uint8_t *from, int32_t sx,
                int32_t width, unsigned bits) {
  const unsigned group = 8 / bits;
  to += x / group;
  from += sx / group;
  const int start = (x % group) * bits, source = (sx % group) * bits;
  const int32_t length = width * bits;
  const size_t last = (start + length - 1) / 8;
  const uint8_t left = uint8_t(255u >> start);
  const uint8_t right = uint8_t(255u << (7 - (start + length - 1) % 8));
  const int shift = source - start;
  if (!shift) {
    const uint8_t a = to[0], b = to[last];
    memmove(to, from, last + 1);
    mergeBits(to[0], uint8_t(~left), a);
    mergeBits(to[last], uint8_t(~right), b);
    return;
  }
  const size_t tail = (source + length - 1) / 8;
  const bool reverse = to == from ? shift < 0 :
      reinterpret_cast<uintptr_t>(to) > reinterpret_cast<uintptr_t>(from);
  for (size_t n = 0; n <= last; ++n) {
    const size_t i = reverse ? last - n : n;
    uint8_t value;
    if (shift > 0) {
      value = uint8_t(from[i] << shift);
      if (i < tail) value |= from[i + 1] >> (8 - shift);
    } else {
      value = i <= tail ? uint8_t(from[i] >> -shift) : 0;
      if (i) value |= uint8_t(from[i - 1] << (8 + shift));
    }
    uint8_t mask = i ? 255 : left;
    if (i == last) mask &= right;
    mergeBits(to[i], mask, value);
  }
}

}  // namespace

GFX_Sprite::GFX_Sprite(NICE_GFX *display) : NICE_GFX(0, 0), display_(display) {
  // Global objects can be constructed before the board initializes PSRAM.
  _psram_enable = true;
}

GFX_Sprite::~GFX_Sprite() { deleteSprite(); }

void *GFX_Sprite::createSprite(int16_t w, int16_t h, uint8_t frames) {
  if (base_) return base_;
  const size_t stride = imagePitch(w, h, depth_);
  if (!stride) return nullptr;
  const size_t bytes = stride * size_t(h);
  const uint8_t count = frames > 1 ? 2 : 1;
  if (bytes > SIZE_MAX / count) return nullptr;
  const bool dma = depth_ == 16 && display_ && display_->DMA_Enabled;
  base_ = reservePages(bytes * count, _psram_enable && !dma);
  if (!base_) return nullptr;

  pitch_ = stride;
  pages_ = count;
  pageBytes_ = bytes;
  page_ = base_;
  _init_width = w;
  _init_height = h;
  cursor_x = cursor_y = 0;
  if (depth_ == 4) createPalette();
  resetAxes(0);
  setPivot(w / 2, h / 2);
  return base_;
}

void GFX_Sprite::deleteSprite() {
  if (!base_) return;
  if (display_ && display_->dmaBusy()) display_->dmaWait();
  free(base_);
  base_ = page_ = nullptr;
  pitch_ = pageBytes_ = 0;
  _width = _height = _init_width = _init_height = 0;
  rotation = 0;
  resetViewport();
  window_ = scrollArea_ = {};
}

bool GFX_Sprite::created() { return base_ != nullptr; }
void *GFX_Sprite::getPointer() { return base_; }

void *GFX_Sprite::frameBuffer(int8_t number) {
  page_ = base_;
  if (page_ && pages_ == 2 && number == 2) page_ += pageBytes_;
  return page_;
}

void *GFX_Sprite::setColorDepth(int8_t bits) {
  const uint8_t depth = bits <= 1 ? 1 : bits <= 4 ? 4 : bits <= 8 ? 8 : 16;
  if (depth == depth_) return base_;
  depth_ = depth;
  if (!base_) return nullptr;
  const int16_t w = _init_width, h = _init_height;
  deleteSprite();
  return createSprite(w, h, pages_);
}

int8_t GFX_Sprite::getColorDepth() { return page_ ? depth_ : 0; }
int16_t GFX_Sprite::width() { return NICE_GFX::width(); }
int16_t GFX_Sprite::height() { return NICE_GFX::height(); }

void GFX_Sprite::setRotation(uint8_t turns) {
  if (depth_ == 1) resetAxes(turns & 3);
}

void GFX_Sprite::resetAxes(uint8_t turns) {
  rotation = turns;
  _width = (rotation & 1) ? _init_height : _init_width;
  _height = (rotation & 1) ? _init_width : _init_height;
  resetViewport();
  window_ = scrollArea_ = {0, 0, _width, _height};
  gap_ = 0;
  nextX_ = nextY_ = 0;
}

uint8_t GFX_Sprite::getRotation() { return rotation; }

void GFX_Sprite::setBitmapColor(uint16_t foreground, uint16_t background) {
  NICE_GFX::setBitmapColor(foreground, background);
  if (display_) display_->setBitmapColor(foreground, background);
}

void GFX_Sprite::createPalette(uint16_t *ram, uint8_t count) {
  if (!ram) { createPalette(); return; }
  if (page_) memcpy(palette_, ram, (count < 16 ? count : 16) * sizeof(uint16_t));
}

void GFX_Sprite::createPalette(const uint16_t *flash, uint8_t count) {
  if (!page_) return;
  if (!flash) {
    flash = default_4bit_palette;
    count = 16;
  }
  for (unsigned i = 0; i < 16 && i < count; ++i) palette_[i] = pgm_read_word(flash + i);
}

void GFX_Sprite::setPaletteColor(uint8_t index, uint16_t color) {
  if (page_ && index < 16) palette_[index] = color;
}

uint16_t GFX_Sprite::getPaletteColor(uint8_t index) {
  return page_ && index < 16 ? palette_[index] : 0;
}

bool GFX_Sprite::clip(Area a, nice_gfx::ClippedRect &visible) const {
  return page_ && !_vpOoB && nice_gfx::clipRect(a.x, a.y, a.w, a.h, _xDatum, _yDatum,
                                                _vpX, _vpY, _vpW, _vpH, visible);
}

// All pixel access below the clipping boundary uses absolute coordinates.
// A quarter-turn maps a whole rectangle to another axis-aligned rectangle.
GFX_Sprite::Area GFX_Sprite::physical(Area a) const {
  if (!rotation || depth_ != 1) return a;
  if (rotation & 1) a = {a.y, a.x, a.h, a.w};
  if (rotation == 1 || rotation == 2) a.x = _init_width - a.x - a.w;
  if (rotation >= 2) a.y = _init_height - a.y - a.h;
  return a;
}

uint16_t GFX_Sprite::encode(uint32_t color) {
  switch (depth_) {
    case 1: return color != 0;
    case 4: return color & 15;
    case 8: return color16to8(uint16_t(color));
    default: return uint16_t(color);
  }
}

uint16_t GFX_Sprite::expand(uint16_t value) const {
  switch (depth_) {
    case 1: {
      const NICE_GFX *colors = display_ ? display_ : this;
      return value ? colors->bitmap_fg : colors->bitmap_bg;
    }
    case 4: return palette_[value];
    case 8: return nice_gfx::rgb332(uint8_t(value));
    default: return value;
  }
}

uint16_t GFX_Sprite::sample(int32_t x, int32_t y) const {
  const Area p = physical({x, y, 1, 1});
  const uint8_t *row = page_ + size_t(p.y) * pitch_;
  if (depth_ == 16) {
    row += size_t(p.x) * 2;
    return uint16_t(uint16_t(row[0]) << 8) | row[1];
  }
  if (depth_ == 8) return row[p.x];
  return readIndex(row[depth_ == 4 ? p.x / 2 : p.x / 8], p.x, depth_);
}

void GFX_Sprite::store(int32_t x, int32_t y, uint16_t value) {
  const Area p = physical({x, y, 1, 1});
  uint8_t *row = page_ + size_t(p.y) * pitch_;
  switch (depth_) {
    case 16:
      row += size_t(p.x) * 2;
      row[0] = uint8_t(value >> 8);
      row[1] = uint8_t(value);
      break;
    case 8: row[p.x] = uint8_t(value); break;
    case 4: mergeBits(row[p.x / 2], (p.x & 1) ? 0x0F : 0xF0, uint8_t(value * 17)); break;
    case 1: mergeBits(row[p.x / 8], 0x80 >> (p.x & 7), value ? 0xFF : 0); break;
  }
}

void GFX_Sprite::drawPixel(int32_t x, int32_t y, uint32_t color) {
  if (!page_ || _vpOoB) return;
  const int64_t px = int64_t(x) + _xDatum, py = int64_t(y) + _yDatum;
  if (px < _vpX || px >= _vpW || py < _vpY || py >= _vpH) return;
  if (depth_ == 16) {
    reinterpret_cast<uint16_t *>(page_)[size_t(py) * _init_width + size_t(px)] = wireWord(uint16_t(color));
  } else {
    store(int32_t(px), int32_t(py), encode(color));
  }
}

uint16_t GFX_Sprite::readPixel(int32_t x, int32_t y) {
  nice_gfx::ClippedRect r;
  return clip({x, y, 1, 1}, r) ? expand(sample(r.x, r.y)) : 0xFFFF;
}

uint16_t GFX_Sprite::readPixelValue(int32_t x, int32_t y) {
  nice_gfx::ClippedRect r;
  return clip({x, y, 1, 1}, r) ? sample(r.x, r.y) : 0xFF;
}

void GFX_Sprite::paint(Area area, uint16_t value) {
  const Area r = physical(area);
  if (r.w <= 0 || r.h <= 0) return;
  uint8_t *row = page_ + pitch_ * size_t(r.y);
  if (r.w == _init_width && (depth_ == 8 || (depth_ == 16 && uint8_t(value) == (value >> 8)))) {
    memset(row, uint8_t(value), pitch_ * size_t(r.h));
    return;
  }
  if (depth_ == 16) {
    row += 2 * size_t(r.x);
    const uint16_t word = wireWord(value);
    if (r.w == _init_width || r.h == 1) {
      fillSpan16(reinterpret_cast<uint16_t *>(row), size_t(r.w) * r.h, word);
      return;
    }
#if NICE_GFX_P4_PIE_MEMORY_AVAILABLE
    if (r.w >= 32) {
      for (int32_t y = 0; y < r.h; ++y)
        fillSpan16(reinterpret_cast<uint16_t *>(row + size_t(y) * pitch_), r.w, word);
      return;
    }
#endif
    if (nice_gfx::detail::fillWordRect16(reinterpret_cast<uint16_t *>(row),
          (pageBytes_ - size_t(row - page_)) / 2, r.w, r.h, pitch_ / 2, word)) return;
    for (int32_t y = 0; y < r.h; ++y) {
      uint8_t *dst = row + size_t(y) * pitch_;
      for (int32_t x = 0; x < r.w; ++x, dst += 2) memcpy(dst, &word, 2);
    }
    return;
  }

  // Only the two partial bytes require read/modify/write. The interior
  // spans are filled in bulk for all three indexed formats.
  const uint8_t pattern = depth_ == 1 ? (value ? 255 : 0) :
                          depth_ == 4 ? uint8_t(value * 17) : uint8_t(value);
  const unsigned perByte = 8 / depth_;
  const size_t first = r.x / perByte, last = (r.x + r.w - 1) / perByte;
  const uint8_t beginMask = 255u >> ((r.x % perByte) * depth_);
  const uint8_t endMask = uint8_t(255u << ((perByte - 1 - (r.x + r.w - 1) % perByte) * depth_));
  for (int32_t y = 0; y < r.h; ++y) {
    uint8_t *dst = row + size_t(y) * pitch_;
    if (first == last) {
      mergeBits(dst[first], beginMask & endMask, pattern);
    } else {
      mergeBits(dst[first], beginMask, pattern);
      memset(dst + first + 1, pattern, last - first - 1);
      mergeBits(dst[last], endMask, pattern);
    }
  }
}

void GFX_Sprite::fillSprite(uint32_t color) {
  if (page_ && !_vpOoB) paint({_vpX, _vpY, _vpW - _vpX, _vpH - _vpY}, encode(color));
}

void GFX_Sprite::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
  // Shape and glyph rasterizers supply many short one-row runs. Clip only
  // along X after the Y test. The common case needs no 64-bit clip.
  if (depth_ == 16 && h == 1) {
    if (!page_ || _vpOoB) return;
    const uint16_t word = wireWord(uint16_t(color));
    if (!_xDatum && !_yDatum && x >= _vpX && y >= _vpY && y < _vpH &&
        w > 0 && w <= _vpW - x) {
      fillSpan16(reinterpret_cast<uint16_t *>(page_) + size_t(y) * _init_width + size_t(x), w, word);
      return;
    }
    const int64_t row = int64_t(y) + _yDatum;
    if (row < _vpY || row >= _vpH) return;
    const int64_t start = int64_t(x) + _xDatum;
    const int64_t left = start < _vpX ? _vpX : start;
    const int64_t right = start + w > _vpW ? _vpW : start + w;
    if (right <= left) return;
    uint16_t *dst = reinterpret_cast<uint16_t *>(page_) + size_t(row) * _init_width + size_t(left);
    fillSpan16(dst, size_t(right - left), word);
    return;
  }
  nice_gfx::ClippedRect r;
  if (clip({x, y, w, h}, r)) paint({r.x, r.y, r.width, r.height}, encode(color));
}

void GFX_Sprite::setWindow(int32_t x, int32_t y, int32_t xEnd, int32_t yEnd) {
  window_ = {};
  nextX_ = x < xEnd ? x : xEnd;
  nextY_ = y < yEnd ? y : yEnd;
  if (x > xEnd) xEnd = x;
  if (y > yEnd) yEnd = y;
  if (page_ && clipWindow(&nextX_, &nextY_, &xEnd, &yEnd))
    window_ = {nextX_, nextY_, xEnd - nextX_ + 1, yEnd - nextY_ + 1};
}

void GFX_Sprite::stream(uint16_t value, uint32_t count) {
  const Area &a = window_;
  if (!a.w) return;
  const uint32_t capacity = uint32_t(a.w) * a.h;
  if (count >= capacity) {
    paint(a, value);
    count %= capacity;
  }
  while (count) {
    const uint32_t room = a.x + a.w - nextX_;
    const int32_t n = int32_t(count < room ? count : room);
    if (n == 1) store(nextX_, nextY_, value);
    else paint({nextX_, nextY_, n, 1}, value);
    count -= n;
    nextX_ += n;
    if (nextX_ == a.x + a.w) {
      nextX_ = a.x;
      if (++nextY_ == a.y + a.h) nextY_ = a.y;
    }
  }
}

void GFX_Sprite::pushColor(uint16_t color) { stream(encode(color), 1); }
void GFX_Sprite::pushColor(uint16_t color, uint32_t count) { stream(encode(color), count); }

void GFX_Sprite::writeColor(uint16_t encoded) {
  const uint16_t value = depth_ == 16 ? wireWord(encoded) :
                         depth_ == 8 ? uint8_t(encoded) : encode(encoded);
  stream(value, 1);
}

void GFX_Sprite::setScrollRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t gap) {
  nice_gfx::ClippedRect r;
  if (!clip({x, y, w, h}, r)) return;
  scrollArea_ = {r.x, r.y, r.width, r.height};
  gap_ = encode(gap);
}

// Translate in physical coordinates, including rotated one-bit pages.
void GFX_Sprite::movePixels(Area src, int32_t dx, int32_t dy) {
  const Area dst = physical({src.x + dx, src.y + dy, src.w, src.h});
  src = physical(src);
  const size_t bytes = depth_ / 8;
  if (bytes && !src.x && !dst.x && src.w == _init_width) {
    memmove(page_ + size_t(dst.y) * pitch_, page_ + size_t(src.y) * pitch_, size_t(src.h) * pitch_);
    return;
  }
  for (int32_t i = 0; i < src.h; ++i) {
    const int32_t row = dst.y > src.y ? src.h - 1 - i : i;
    const uint8_t *from = page_ + size_t(src.y + row) * pitch_;
    uint8_t *to = page_ + size_t(dst.y + row) * pitch_;
    if (bytes) memmove(to + dst.x * bytes, from + src.x * bytes, src.w * bytes);
    else copyPacked(to, dst.x, from, src.x, src.w, depth_);
  }
}

void GFX_Sprite::scroll(int16_t dx, int16_t dy) {
  if (!page_ || (!dx && !dy)) return;
  const Area a = scrollArea_;
  nice_gfx::ClippedRect overlap;
  if (!nice_gfx::clipRect(a.x, a.y, a.w, a.h, dx, dy, a.x, a.y, a.x + a.w, a.y + a.h, overlap)) {
    paint(a, gap_);
    return;
  }
  const Area source{overlap.x - dx, overlap.y - dy, overlap.width, overlap.height};
  if (depth_ >= 8 && a.w == _init_width && overlap.width >= a.w / 2) {
    // Horizontal spill between consecutive rows lands entirely inside the
    // exposed strip. One overlap-safe move can cover the entire rectangle.
    const size_t bytes = depth_ / 8;
    const size_t length = size_t(overlap.height - 1) * pitch_ + size_t(overlap.width) * bytes;
    memmove(page_ + size_t(overlap.y) * pitch_ + size_t(overlap.x) * bytes,
            page_ + size_t(source.y) * pitch_ + size_t(source.x) * bytes, length);
  } else {
    movePixels(source, dx, dy);
  }
  if (dx) paint({dx > 0 ? a.x : a.x + overlap.width, overlap.y, a.w - overlap.width, overlap.height}, gap_);
  if (dy) paint({a.x, dy > 0 ? a.y : a.y + overlap.height, a.w, a.h - overlap.height}, gap_);
}

void GFX_Sprite::pushImage(int32_t x, int32_t y, int32_t w, int32_t h,
                           uint16_t *ram, uint8_t sourceBits) {
  blit({x, y, w, h}, ram, sourceBits, false, _swapBytes);
}

void GFX_Sprite::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *flash) {
#if defined(ESP8266) || defined(__AVR__)
  blit({x, y, w, h}, flash, 0, true, _swapBytes);
#else
  blit({x, y, w, h}, flash, 0, false, _swapBytes);
#endif
}

void GFX_Sprite::blit(Area a, const void *data, uint8_t bits, bool flash, bool native) {
  nice_gfx::ClippedRect r;
  if (!data || !clip(a, r)) return;
  if (!bits) bits = depth_ < 8 ? depth_ : 16;
  if (bits != depth_ && !(bits == 16 && depth_ == 8)) return;
  const size_t stride = imagePitch(a.w, a.h, bits);
  if (!stride) return;
  if (data == page_ && bits == depth_ && !rotation && !flash &&
      stride == pitch_ && (bits != 16 || !native)) {
    movePixels({r.sourceX, r.sourceY, r.width, r.height}, r.x - r.sourceX, r.y - r.sourceY);
    return;
  }

  const size_t step = bits >= 8 ? 1 : 8 / bits;
  const bool bulk = !flash && !rotation && bits == depth_;
  const uint8_t *src = static_cast<const uint8_t *>(data) + size_t(r.sourceY) * stride;
  uint8_t *dst = page_ + (bulk ? size_t(r.y) * pitch_ : 0);
  const uintptr_t s = reinterpret_cast<uintptr_t>(src), d = reinterpret_cast<uintptr_t>(dst);
  const bool reverse = d > s && d - s < stride * size_t(r.height);
  if (bulk && bits >= 8 && stride == pitch_ && r.width == _init_width) {
    const size_t bytes = pitch_ * size_t(r.height);
    if (bits == 16 && native && (s > d ? s - d : d - s) >= bytes) {
      nice_gfx::copyPixels(dst, src, bytes / 2, nice_gfx::PixelOrder::Native);
    } else {
      memmove(dst, src, bytes);
      if (bits == 16 && native) nice_gfx::copyPixels(dst, dst, bytes / 2, nice_gfx::PixelOrder::Native);
    }
    return;
  }
  for (int32_t i = 0; i < r.height; ++i) {
    const int32_t row = reverse ? r.height - i - 1 : i;
    const uint8_t *line = src + size_t(row) * stride;
    if (bulk) {
      uint8_t *out = dst + size_t(row) * pitch_;
      if (bits < 8) {
        copyPacked(out, r.x, line, r.sourceX, r.width, bits);
      } else {
        out += size_t(r.x) * (bits / 8);
        memmove(out, line + size_t(r.sourceX) * (bits / 8), size_t(r.width) * (bits / 8));
        if (bits == 16 && native) nice_gfx::copyPixels(out, out, r.width, nice_gfx::PixelOrder::Native);
      }
      continue;
    }
    for (int32_t col = 0; col < r.width; ++col) {
      const size_t x = size_t(r.sourceX + col);
      uint16_t value;
      if (bits == 16) {
        if (flash) value = pgm_read_word(line + x * 2);
        else memcpy(&value, line + x * 2, 2);
        if (!native) value = wireWord(value);
        if (depth_ == 8) value = color16to8(value);
      } else {
        const uint8_t *p = line + x / step;
        value = readIndex(flash ? pgm_read_byte(p) : *p, x, bits);
      }
      store(r.x + col, r.y + row, value);
    }
  }
}

bool GFX_Sprite::pushToSprite(GFX_Sprite *target, int32_t x, int32_t y) {
  if (!page_ || !target || !target->page_) return false;
  if (target->depth_ != depth_ && !(depth_ == 16 && target->depth_ == 8)) return false;
  target->blit({x, y, _init_width, _init_height}, page_, depth_, false, false);
  return true;
}

bool GFX_Sprite::pushToSprite(GFX_Sprite *target, int32_t x, int32_t y, uint16_t key) {
  if (!page_ || !target || target == this || !target->page_ || depth_ == 4) return false;
  if (target->depth_ != depth_ && !(depth_ == 16 && target->depth_ == 8)) return false;
  nice_gfx::ClippedRect r;
  if (!target->clip({x, y, _width, _height}, r)) return true;
  const uint16_t skip = encode(key);
  for (int32_t i = 0; i < r.height; ++i) {
    for (int32_t j = 0; j < r.width; ++j) {
      const uint16_t v = sample(r.sourceX + j, r.sourceY + i);
      if (depth_ == 1 ? expand(v) == key : v == skip) continue;
      target->store(r.x + j, r.y + i, depth_ == target->depth_ ? v : color16to8(v));
    }
  }
  return true;
}

void GFX_Sprite::pushSprite(int32_t x, int32_t y) {
  presentRegion(x, y, {0, 0, _init_width, _init_height}, -1);
}

void GFX_Sprite::pushSprite(int32_t x, int32_t y, uint16_t key) {
  presentRegion(x, y, {0, 0, _init_width, _init_height}, depth_ == 1 ? 0 : encode(key));
}

bool GFX_Sprite::pushSprite(int32_t x, int32_t y, int32_t sx, int32_t sy, int32_t w, int32_t h) {
  nice_gfx::ClippedRect r;
  if (!nice_gfx::clipRect(sx, sy, w, h, 0, 0, 0, 0, _init_width, _init_height, r)) return false;
  return presentRegion(x, y, {r.x, r.y, r.width, r.height}, -1);
}

// Present from physical storage. Preserve the original pitch when either
// endpoint is clipped, even for a crop starting in the middle of a byte.
bool GFX_Sprite::presentRegion(int32_t x, int32_t y, Area source, int32_t key) {
  if (!page_ || !display_) return false;
  if (int64_t(x) + source.w > INT32_MAX || int64_t(y) + source.h > INT32_MAX) return false;
  NICE_GFX &out = *display_;
  nice_gfx::ClippedRect r;
  if (out._vpOoB || !nice_gfx::clipRect(x, y, source.w, source.h, out._xDatum, out._yDatum,
                                        out._vpX, out._vpY, out._vpW, out._vpH, r)) return true;
  r.sourceX += source.x;
  r.sourceY += source.y;

  using namespace nice_gfx;
  if (depth_ == 16) {
    const auto address = [&](int32_t sx, int32_t sy) {
      return page_ + size_t(sy) * pitch_ + size_t(sx) * 2;
    };
    if (key < 0)
      return out.flush(r.x, r.y, PixelView(address(r.sourceX, r.sourceY), r.width, r.height,
                                           _init_width, PixelOrder::Wire), false) == Status::Ok;
    return rasterRuns(r, [&](int32_t sx, int32_t sy) {
      const uint8_t *p = address(sx, sy);
      return (uint16_t(p[0]) << 8 | p[1]) != key;
    }, [&](int32_t tx, int32_t ty, int32_t sx, int32_t sy, int32_t n) {
      return out.flush(tx, ty, PixelView(address(sx, sy), n, 1, 0, PixelOrder::Wire), false);
    }) == Status::Ok;
  }

  if (source.x == 0 && source.w == _init_width) {
    uint8_t *start = page_ + size_t(source.y) * pitch_;
    uint16_t *colors = depth_ == 4 ? palette_ : nullptr;
    if (key < 0) out.pushImage(x, y, source.w, source.h, start, depth_ == 8, colors);
    else out.pushImage(x, y, source.w, source.h, start, uint8_t(key), depth_ == 8, colors);
    return out.lastError() == Status::Ok;
  }

  WriteScope batch(out);
  const auto read = [&](size_t offset) { return page_[offset]; };
  const auto send = [&](int32_t tx, int32_t ty, const uint16_t *pixels, size_t n) {
    return out.flush(tx, ty, PixelView(pixels, n), false);
  };
  const uint16_t fg = out.bitmap_fg, bg = out.bitmap_bg;
  if (depth_ == 1) return rasterIndexed<1>(_init_width, r, read, nullptr, fg, bg, key, send) == Status::Ok;
  if (depth_ == 4) return rasterIndexed<4>(_init_width, r, read, palette_, fg, bg, key, send) == Status::Ok;
  return rasterIndexed<8>(_init_width, r, read, nullptr, fg, bg, key, send) == Status::Ok;
}

namespace {

struct Footprint {
  int32_t left, top, right, bottom;

  bool place(int32_t x, int32_t y, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    left += x; top += y; right += x; bottom += y;
    if (left < x0) left = x0;
    if (top < y0) top = y0;
    if (right >= x1) right = x1 - 1;
    if (bottom >= y1) bottom = y1 - 1;
    return left <= right && top <= bottom;
  }

  static int16_t narrow(int32_t v) {
    return v < INT16_MIN ? INT16_MIN : v > INT16_MAX ? INT16_MAX : int16_t(v);
  }

  bool report(int16_t *x0, int16_t *y0, int16_t *x1, int16_t *y1) const {
    if (!x0 || !y0 || !x1 || !y1) return false;
    *x0 = narrow(left);
    *y0 = narrow(top);
    *x1 = narrow(right);
    *y1 = narrow(bottom);
    return true;
  }
};

// Inverse nearest-neighbor sampling, Q16. Project the center and the two
// half-extents of the pixel cells. Using the determinant of this same
// quantized transform keeps the bounds conservative even for distant pivots.
struct Turn {
  enum : int32_t { unit = 65536 };
  int32_t c, s;

  explicit Turn(int16_t degrees) {
    const float radians = (degrees % 360) * (3.14159265358979323846f / 180.0f);
    c = int32_t(lroundf(cosf(radians) * unit));
    s = int32_t(lroundf(sinf(radians) * unit));
  }

  Footprint bounds(int32_t w, int32_t h, int32_t px, int32_t py) const {
    const int64_t cx = w - 1 - 2 * px, cy = h - 1 - 2 * py;
    const int64_t u = c * cx - s * cy, v = s * cx + c * cy;
    const int64_t ac = c < 0 ? -c : c, as = s < 0 ? -s : s;
    const int64_t rx = ac * w + as * h, ry = as * w + ac * h;
    const int64_t determinant = ac * ac + as * as;
    const auto lower = [&](int64_t n) {
      const int64_t scaled = n * (unit / 2);
      return int32_t((scaled + (scaled > 0 ? determinant - 1 : 0)) / determinant);
    };
    return {lower(u - rx), lower(v - ry), -lower(-u - rx), -lower(-v - ry)};
  }

  // Restrict a scanline to the section inside one source axis. Pixel
  // stepping then needs no range checks, divisions or floats.
  static bool constrainSpan(int64_t start, int32_t step, int64_t end, int32_t &lo, int32_t &hi) {
    if (!step) return start >= 0 && start < end;
    if (step < 0) {
      start = end - 1 - start;
      step = -step;
    }
    if (start + int64_t(hi) * step < 0 || start + int64_t(lo) * step >= end) return false;
    if (start + int64_t(lo) * step < 0) lo = int32_t((step - 1 - start) / step);
    if (start + int64_t(hi) * step >= end) hi = int32_t((end - 1 - start) / step);
    return lo <= hi;
  }
};

}  // namespace

void GFX_Sprite::getRotatedBounds(int16_t degrees, int16_t w, int16_t h, int16_t pivotX, int16_t pivotY,
                                  int16_t *left, int16_t *top, int16_t *right, int16_t *bottom) {
  Turn(degrees).bounds(w, h, pivotX, pivotY).report(left, top, right, bottom);
}

bool GFX_Sprite::getRotatedBounds(int16_t degrees, int16_t *left, int16_t *top,
                                  int16_t *right, int16_t *bottom) {
  return boundsOn(display_, degrees, left, top, right, bottom);
}

bool GFX_Sprite::getRotatedBounds(GFX_Sprite *target, int16_t degrees,
                                  int16_t *left, int16_t *top, int16_t *right, int16_t *bottom) {
  return boundsOn(target, degrees, left, top, right, bottom);
}

bool GFX_Sprite::boundsOn(NICE_GFX *target, int16_t degrees,
                          int16_t *left, int16_t *top, int16_t *right, int16_t *bottom) {
  if (!page_ || !target || target->_vpOoB) return false;
  auto box = Turn(degrees).bounds(_width, _height, _xPivot, _yPivot);
  return box.place(target->_xPivot, target->_yPivot, target->_vpX, target->_vpY,
                   target->_vpW, target->_vpH) && box.report(left, top, right, bottom);
}

bool GFX_Sprite::pushRotated(int16_t degrees, uint32_t key) {
  return project(display_, nullptr, degrees, key);
}

bool GFX_Sprite::pushRotated(GFX_Sprite *target, int16_t degrees, uint32_t key) {
  if (!target || !target->page_ || target == this || target->depth_ == 4 || depth_ == 4) return false;
  return project(target, target, degrees, key);
}

bool GFX_Sprite::project(NICE_GFX *target, GFX_Sprite *memory, int16_t degrees, uint32_t key) {
  if (!page_ || !target || target->_vpOoB) return false;
  const Turn turn(degrees);
  auto box = turn.bounds(_width, _height, _xPivot, _yPivot);
  if (!box.place(target->_xPivot, target->_yPivot, target->_vpX, target->_vpY,
                 target->_vpW, target->_vpH)) return false;

  const int64_t dx = box.left - target->_xPivot;
  const int64_t dy = box.top - target->_yPivot;
  int64_t u = int64_t(_xPivot) * Turn::unit + Turn::unit / 2 + turn.c * dx + turn.s * dy;
  int64_t v = int64_t(_yPivot) * Turn::unit + Turn::unit / 2 + turn.c * dy - turn.s * dx;
  const int64_t uLimit = int64_t(_width) * Turn::unit, vLimit = int64_t(_height) * Turn::unit;
  const bool masked = key <= 0xFFFF;
  const uint16_t skip = encode(key);
  WriteScope batch(*target);
  uint16_t pixels[nice_gfx::pixelBufferPixels];
  for (int32_t y = box.top; y <= box.bottom; ++y, u += turn.s, v += turn.c) {
    int32_t first = 0, last = box.right - box.left;
    if (!Turn::constrainSpan(u, turn.c, uLimit, first, last) ||
        !Turn::constrainSpan(v, -turn.s, vLimit, first, last)) continue;
    uint32_t sx = uint32_t(u + int64_t(first) * turn.c);
    uint32_t sy = uint32_t(v - int64_t(first) * turn.s);
    size_t used = 0;
    for (int32_t j = first; j <= last; ++j, sx += turn.c, sy -= turn.s) {
      const uint16_t value = sample(sx >> 16, sy >> 16);
      const bool hidden = masked && (depth_ == 1 ? expand(value) == key : value == skip);
      const int32_t x = box.left + j;
      if (memory) {
        if (!hidden) {
          const uint16_t dest = memory->depth_ == depth_ ? value : memory->encode(expand(value));
          memory->store(x, y, dest);
        }
        continue;
      }
      if (!hidden) pixels[used++] = expand(value);
      if (used && (hidden || j == last || used == nice_gfx::pixelBufferPixels)) {
        const int32_t begin = x + !hidden - int32_t(used);
        if (target->flush(begin, y, nice_gfx::PixelView(pixels, used), false) != nice_gfx::Status::Ok)
          return false;
        used = 0;
      }
    }
  }
  return true;
}
