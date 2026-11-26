#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "../../Core/CachedZoomSampling.h"
#include "../../Display/Transport.h"

namespace nice_gfx { namespace platform { namespace detail {

inline uint32_t divideRgb565DimLanes(uint32_t numerators) {
  return ((numerators + 0x00010001u + ((numerators >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
}

// Each channel numerator fits inside its 16-bit lane. The resulting packed
// RGB565 channels use the ordinary modal backdrop's exact floor rounding.
inline uint32_t dimRotatedRgb565(uint32_t pixels, uint32_t keep) {
  const uint32_t red = divideRgb565DimLanes(((pixels >> 11) & 0x001f001fu) * keep);
  const uint32_t green = divideRgb565DimLanes(((pixels >> 5) & 0x003f003fu) * keep);
  const uint32_t blue = divideRgb565DimLanes((pixels & 0x001f001fu) * keep);
  return (red << 11) | (green << 5) | blue;
}

inline void copyDimRotatedRgb565(uint16_t *destination, const uint16_t *source, size_t pixels, uint8_t keep) {
  if (keep == 255) {
    std::memcpy(destination, source, pixels * sizeof(uint16_t));
    return;
  }
  if (!keep) {
    std::memset(destination, 0, pixels * sizeof(uint16_t));
    return;
  }
#if defined(__GNUC__) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  if (!((reinterpret_cast<uintptr_t>(destination) ^ reinterpret_cast<uintptr_t>(source)) & 3u)) {
    if (pixels && (reinterpret_cast<uintptr_t>(destination) & 3u)) {
      *destination++ = uint16_t(dimRotatedRgb565(*source++, keep));
      --pixels;
    }
    using Word = uint32_t __attribute__((__may_alias__));
    auto *to = reinterpret_cast<Word *>(destination);
    const auto *from = reinterpret_cast<const Word *>(source);
    const size_t pairs = pixels / 2;
    for (size_t i = 0; i < pairs; ++i) to[i] = dimRotatedRgb565(from[i], keep);
    destination += pairs * 2;
    source += pairs * 2;
    pixels &= 1u;
  }
#endif
  while (pixels--) *destination++ = uint16_t(dimRotatedRgb565(*source++, keep));
}

// One table build amortizes over a full scanout. The table is immutable while
// the two portrait painters transform disjoint rows. The fixed worker stack
// borrows it from the owner and does not allocate a second copy.
class Rgb565DimLut {
 public:
  explicit Rgb565DimLut(uint8_t keep) {
    for (unsigned channel = 0; channel < 32; ++channel) red_[channel] = uint16_t((channel * keep / 255) << 11);
    for (unsigned green = 0; green < 64; ++green) {
      const auto scaledGreen = uint16_t((green * keep / 255) << 5);
      for (unsigned blue = 0; blue < 32; ++blue) {
        greenBlue_[green * 32 + blue] = uint16_t(scaledGreen | (red_[blue] >> 11));
      }
    }
  }

#if defined(__GNUC__)
  __attribute__((noinline))
#endif
  void apply(uint16_t *pixels, size_t count) const {
    for (size_t i = 0; i < count; ++i) {
      const auto rgb = pixels[i];
      pixels[i] = uint16_t(red_[rgb >> 11] | greenBlue_[rgb & 0x7ff]);
    }
  }

 private:
  uint16_t red_[32], greenBlue_[64 * 32];
};

inline void dimFullRotatedRgb565(uint16_t *pixels, size_t count, uint8_t keep) {
  if (keep == 255) return;
  if (keep) Rgb565DimLut(keep).apply(pixels, count);
  else std::memset(pixels, 0, count * sizeof(uint16_t));
}

// The damage rectangles use logical coordinates and fit the rotated surface.
// Inherited pixels are already dimmed. Visit each updated pixel only once,
// including when callers submit overlapping rectangles in the same frame.
inline void dimRotatedRgb565Damage(uint16_t *pixels, int32_t stride, const DirtyRect *damage,
                                  size_t count, int32_t firstRow, int32_t lastRow, uint8_t keep) {
  if (keep == 255 || !count) return;
  if (count == 1 && damage[0].height == stride) {
    auto *first = pixels + size_t(firstRow) * stride;
    copyDimRotatedRgb565(first, first, size_t(lastRow - firstRow) * stride, keep);
    return;
  }
  for (int32_t row = firstRow; row < lastRow; ++row) {
    for (int32_t cursor = 0; cursor < stride;) {
      int32_t left = stride, right = stride;
      for (size_t index = 0; index < count; ++index) {
        const auto &area = damage[index];
        if (row < area.x || row >= area.x + area.width || stride - area.y <= cursor) continue;
        const int32_t start = std::max(cursor, stride - area.y - area.height);
        if (start < left) {
          left = start;
          right = stride - area.y;
        }
      }
      if (left == stride) break;
      auto *span = pixels + size_t(row) * stride + left;
      copyDimRotatedRgb565(span, span, right - left, keep);
      cursor = right;
    }
  }
}

// Caller proves complete bounds and non-aliasing before borrowing any of
// these physical images. The foreground rectangle and source origin are
// already in the same clockwise-rotated coordinates as the images.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((noinline, optimize("O3")))
#endif
inline void composeRotatedRgb565(uint16_t *destination, const uint16_t *background, const uint16_t *foreground,
                                 size_t width, size_t height, DirtyRect area,
                                 size_t sourceX, size_t sourceY, uint8_t keep) {
  const size_t left = size_t(area.x), top = size_t(area.y);
  const size_t right = left + size_t(area.width), bottom = top + size_t(area.height);
  copyDimRotatedRgb565(destination, background, top * width, keep);
  for (size_t y = top; y < bottom; ++y) {
    auto *output = destination + y * width;
    const auto *host = background + y * width;
    const auto *panel = foreground + (sourceY + y - top) * width + sourceX;
    copyDimRotatedRgb565(output, host, left, keep);
    std::memcpy(output + left, panel, size_t(area.width) * sizeof(uint16_t));
    copyDimRotatedRgb565(output + right, host + right, width - right, keep);
  }
  copyDimRotatedRgb565(destination + bottom * width, background + bottom * width, (height - bottom) * width, keep);
}

// The declared damage and both source footprints are already validated. Leave
// undamaged scanout pixels owned by the display backend's inheritance path.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((noinline, optimize("Os")))
#endif
inline void composeRotatedRgb565Damage(uint16_t *destination, const uint16_t *background, const uint16_t *foreground,
                                       size_t stride, DirtyRect damage, DirtyRect area,
                                       size_t sourceX, size_t sourceY, uint8_t keep) {
  const int32_t right = damage.x + damage.width, bottom = damage.y + damage.height;
  const int32_t left = std::max(damage.x, area.x), end = std::min(right, area.x + area.width);
  const int32_t areaBottom = area.y + area.height;
  for (int32_t y = damage.y; y < bottom; ++y) {
    auto *output = destination + size_t(y) * stride;
    const auto *host = background + size_t(y) * stride;
    if (left >= end || y < area.y || y >= areaBottom) {
      copyDimRotatedRgb565(output + damage.x, host + damage.x, size_t(damage.width), keep);
      continue;
    }
    const auto *panel = foreground + (sourceY + size_t(y - area.y)) * stride + sourceX + size_t(left - area.x);
    if (left > damage.x) copyDimRotatedRgb565(output + damage.x, host + damage.x, size_t(left - damage.x), keep);
    std::memcpy(output + left, panel, size_t(end - left) * sizeof(uint16_t));
    if (end < right) copyDimRotatedRgb565(output + end, host + end, size_t(right - end), keep);
  }
}

// The UI's logical sample uses a Q16 step in X and an exact integer ratio in
// Y. A clockwise rotated target reverses logical Y within its physical rows.
// Build one column map for the whole window and reuse it across all damage.
inline void sampleMappedRgb565Row(uint16_t *output, const uint16_t *input, const uint16_t *columns, size_t count) {
#if defined(__GNUC__) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  // The S31 PSRAM bus is considerably faster when writes can be issued as
  // aligned words. Pack two independently sampled pixels without changing
  // nearest-neighbor choices at either end of a clipped row.
  if (count && (reinterpret_cast<uintptr_t>(output) & 3u)) {
    *output++ = input[*columns++];
    --count;
  }
  using Word = uint32_t __attribute__((__may_alias__));
  auto *words = reinterpret_cast<Word *>(output);
  const size_t pairs = count / 2;
  for (size_t i = 0; i < pairs; ++i) {
    const auto first = input[columns[2 * i]];
    const auto second = input[columns[2 * i + 1]];
    words[i] = uint32_t(first) | (uint32_t(second) << 16);
  }
  output += pairs * 2;
  columns += pairs * 2;
  count &= 1u;
#endif
  while (count--) *output++ = input[*columns++];
}

template<bool PaintBackdrop>
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((noinline, optimize("O3")))
#endif
inline void composeRotatedZoomRgb565Rows(uint16_t *target, const uint16_t *source, size_t stride,
                                        DirtyRect viewport, DirtyRect window, const DirtyRect *damage,
                                        size_t count, uint16_t *columns, const uint16_t *backdrop) {
  if (window.x == viewport.x && window.y == viewport.y &&
      window.width == viewport.width && window.height == viewport.height) {
    for (size_t i = 0; i < count; ++i) {
      const auto &area = damage[i];
      const auto left = stride - size_t(area.y + area.height);
      for (int32_t row = area.x; row < area.x + area.width; ++row) {
        const size_t offset = size_t(row) * stride + left;
        std::memcpy(target + offset, source + offset, size_t(area.height) * sizeof(uint16_t));
      }
    }
    return;
  }
  const int32_t left = int32_t(stride) - window.y - window.height;
  const int32_t right = left + window.height;
  for (int32_t column = left; column < right; ++column) {
    const int32_t logicalY = int32_t(stride) - 1 - column;
    const int32_t sample = viewport.y + int32_t(rgb565_zoom::cachedZoomSourceY(logicalY - window.y, viewport.height, window.height));
    columns[column] = uint16_t(stride - 1 - sample);
  }
  const uint32_t stepX = rgb565_zoom::cachedZoomStepX(viewport.width, window.width);
  for (size_t i = 0; i < count; ++i) {
    const auto &area = damage[i];
    const int32_t firstColumn = int32_t(stride) - area.y - area.height;
    const int32_t lastColumn = firstColumn + area.height;
    const int32_t sampleLeft = PaintBackdrop ? std::max(firstColumn, left) : firstColumn;
    const int32_t sampleRight = PaintBackdrop ? std::min(lastColumn, right) : lastColumn;
    const int32_t firstRow = PaintBackdrop ? std::max(area.x, window.x) : area.x;
    const int32_t lastRow = std::min(area.x + area.width, window.x + window.width);
    const auto copyBackdrop = [&](int32_t row, int32_t begin, int32_t end) {
      const auto offset = size_t(row) * stride + begin;
      std::memcpy(target + offset, backdrop + offset, size_t(end - begin) * sizeof(uint16_t));
    };
    uint32_t sample = uint32_t(firstRow - window.x) * stepX;
    for (int32_t row = area.x; row < area.x + area.width; ++row) {
      if constexpr (PaintBackdrop) {
        if (row < firstRow || row >= lastRow || sampleLeft >= sampleRight) {
          copyBackdrop(row, firstColumn, lastColumn);
          continue;
        }
        if (firstColumn < sampleLeft) copyBackdrop(row, firstColumn, sampleLeft);
        if (sampleRight < lastColumn) copyBackdrop(row, sampleRight, lastColumn);
      }
      const auto *input = source + (size_t(viewport.x) + (sample >> 16)) * stride;
      auto *output = target + size_t(row) * stride;
      sampleMappedRgb565Row(output + sampleLeft, input, columns + sampleLeft, size_t(sampleRight - sampleLeft));
      sample += stepX;
    }
  }
}

inline void composeRotatedZoomRgb565(uint16_t *target, const uint16_t *source, size_t stride,
                                    DirtyRect viewport, DirtyRect window, const DirtyRect *damage,
                                    size_t count, uint16_t *columns, const uint16_t *backdrop = nullptr) {
  if (backdrop) composeRotatedZoomRgb565Rows<true>(target, source, stride, viewport, window, damage, count, columns, backdrop);
  else composeRotatedZoomRgb565Rows<false>(target, source, stride, viewport, window, damage, count, columns, nullptr);
}

}}} // namespace nice_gfx::platform::detail
