#pragma once

#include "../../../Core/Rgb565Blend.h"
#include "../../../Display/Transport.h"
#include "RotatedRgb565Composition.h"
#include <algorithm>
#include <cstring>

namespace nice_gfx { namespace platform { namespace detail {

// Intersect against an already bounded display rectangle. Promoting endpoints
// allows an offscreen layer or clip to approach either int32 limit safely.
inline DirtyRect clipDeckRect(const DirtyRect &inside, const DirtyRect &other) {
  const auto left = std::max(inside.x, other.x), top = std::max(inside.y, other.y);
  const auto right = std::min(int64_t(inside.x) + inside.width, int64_t(other.x) + other.width);
  const auto bottom = std::min(int64_t(inside.y) + inside.height, int64_t(other.y) + other.height);
  return right > left && bottom > top ? DirtyRect(left, top, int32_t(right - left), int32_t(bottom - top)) : DirtyRect{};
}

inline void blendDeckPixel(uint16_t &destination, uint16_t source, uint8_t alpha) {
  if (alpha == 255) destination = source;
  else if (alpha) destination = rgb565::color(source, destination, alpha);
}

inline void composeDeckDirectRow(uint16_t *output, const uint16_t *pixels, const uint8_t *alpha, size_t count) {
  if (!alpha) {
    std::memcpy(output, pixels, count * sizeof(uint16_t));
    return;
  }
  for (; count >= 4; count -= 4, output += 4, pixels += 4, alpha += 4) {
    uint32_t cover;
    std::memcpy(&cover, alpha, sizeof(cover));
    if (cover == UINT32_MAX) std::memcpy(output, pixels, 4 * sizeof(uint16_t));
    else if (cover) for (size_t i = 0; i < 4; ++i) blendDeckPixel(output[i], pixels[i], alpha[i]);
  }
  for (size_t i = 0; i < count; ++i) blendDeckPixel(output[i], pixels[i], alpha[i]);
}

inline void composeDeckSpan(uint16_t *output, const uint16_t *pixels, const uint8_t *alpha,
                            const uint16_t *map, size_t inputFirst, size_t count) {
  if (!count) return;
  if (!map) {
    composeDeckDirectRow(output, pixels + inputFirst, alpha ? alpha + inputFirst : nullptr, count);
    return;
  }
  if (alpha) for (size_t i = 0; i < count; ++i) blendDeckPixel(output[i], pixels[map[i]], alpha[map[i]]);
#if defined(CONFIG_IDF_TARGET_ESP32S31)
  else sampleMappedRgb565Row(output, pixels, map, count);
#else
  else for (size_t i = 0; i < count; ++i) output[i] = pixels[map[i]];
#endif
}

// Coalesce the same column map into a few large spans when scaling is slight.
struct DeckCopyRun {
  uint16_t target, source, length;
};

inline size_t planDeckCopyRuns(const uint16_t *map, size_t count, DeckCopyRun (&runs)[8]) {
  if (!map || count < 96) return 0;
  size_t first = 0, used = 0;
  for (size_t i = 1; i <= count; ++i) {
    if (i < count && uint32_t(map[i - 1]) + 1u == map[i]) continue;
    runs[used++] = {uint16_t(first), map[first], uint16_t(i - first)};
    if (i == count) return used;
    if (used == sizeof(runs) / sizeof(runs[0])) return 0;
    first = i;
  }
  return 0;
}

inline void copyDeckRuns(uint16_t *output, const uint16_t *pixels, const DeckCopyRun *runs, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const auto &run = runs[i];
    std::memcpy(output + run.target, pixels + run.source, size_t(run.length) * sizeof(uint16_t));
  }
}

// Both extents fit 14 bits. Split sampling into the margin, content, and
// trailing margin when a content box has been supplied.
inline uint32_t sampleDeckAxis(uint32_t offset, uint32_t sourceSize, uint32_t targetSize,
                               uint32_t sourceStart, uint32_t sourceContent,
                               uint32_t targetStart, uint32_t targetContent) {
  if (!targetContent) return offset * sourceSize / targetSize;
  if (offset < targetStart) return offset * sourceStart / targetStart;
  const uint32_t targetEnd = targetStart + targetContent;
  if (offset < targetEnd) return sourceStart + (offset - targetStart) * sourceContent / targetContent;
  const uint32_t sourceEnd = sourceStart + sourceContent;
  if (sourceEnd == sourceSize) return sourceSize - 1;
  return sourceEnd + (offset - targetEnd) * (sourceSize - sourceEnd) / (targetSize - targetEnd);
}

struct DeckBackdropBand {
  DirtyRect area;
  const CachedDeckLayer *layer;
};

// A guaranteed opaque span can replace the backdrop without first reading it.
// Require disjoint patches so no other layer can blend over an omitted span.
// Layers can share logical X when separated along Y (for example a portrait
// card and its footer). Order by descending Y for clockwise physical rows.
inline size_t opaqueDeckBackdropBands(const CachedDeckComposition &composition, const DirtyRect &dirty,
                                      DeckBackdropBand (&bands)[4]) {
  size_t count = 0;
  for (size_t i = 0; i < composition.count; ++i) {
    const auto &layer = composition.layers[i];
    const auto patch = clipDeckRect(clipDeckRect(dirty, layer.area), layer.clip);
    if (!patch.width || !patch.height) continue;
    if (layer.alpha && !layer.alphaCorner) return 0;
    for (size_t j = 0; j < count; ++j) {
      if (clipDeckRect(patch, bands[j].area).width) return 0;
    }
    size_t at = count++;
    while (at && bands[at - 1].area.y < patch.y) { bands[at] = bands[at - 1]; --at; }
    bands[at] = {patch, &layer};
  }
  for (size_t i = 0; i < count; ++i) {
    auto &patch = bands[i].area;
    const auto &layer = *bands[i].layer;
    const auto edge = layer.alphaCorner;
    if (!edge) continue;
    const uint32_t sourceWidth = uint32_t(layer.pixels.height);
    const auto &from = layer.sourceContent;
    const auto &to = layer.targetContent;
    const auto lower = [&](uint32_t required) {
      uint32_t first = uint32_t(patch.x - layer.area.x);
      uint32_t last = first + uint32_t(patch.width);
      while (first < last) {
        const auto middle = first + (last - first) / 2;
        const auto sample = sampleDeckAxis(middle, sourceWidth, layer.area.width, from.x, from.width, to.x, to.width);
        if (sample < required) first = middle + 1;
        else last = middle;
      }
      return layer.area.x + int32_t(first);
    };
    const auto start = lower(edge), end = lower(sourceWidth - edge);
    patch.x = start;
    patch.width = end - start;
  }
  return count;
}

// The caller validates native source storage, scratch columns, damage and
// non-aliasing. Each physical row is one logical X, with logical Y reversed.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((noinline, optimize("O3")))
#endif
inline void composeRotatedDeck565(uint16_t *output, size_t width, const CachedDeckComposition &composition,
                                  const DirtyRect *damage, size_t damageCount, uint16_t *columns,
                                  size_t outputStride = 0) {
  if (!outputStride) outputStride = width;
  const auto *background = reinterpret_cast<const uint16_t *>(composition.background.data);
  const auto &viewport = composition.area;
  for (size_t i = 0; i < damageCount; ++i) {
    // Recompose each patch from the background so overlapping dirty regions
    // never apply a translucent layer more than once to the same output.
    const auto &dirty = damage[i];
    const int32_t dirtyBottom = dirty.y + dirty.height;
    const size_t outColumn = width - dirtyBottom;
    const size_t backgroundColumn = viewport.y + viewport.height - dirtyBottom;
    DeckBackdropBand opaque[4];
    const size_t bandCount = opaqueDeckBackdropBands(composition, dirty, opaque);
    if (!bandCount && size_t(dirty.height) == width && outputStride == width && composition.background.stride == width) {
      // The whole damage already forms one contiguous transfer.
      std::memcpy(output + size_t(dirty.x) * width, background + size_t(dirty.x - viewport.x) * width,
                  size_t(dirty.width) * width * sizeof(uint16_t));
    } else {
      for (int32_t row = dirty.x; row < dirty.x + dirty.width; ++row) {
        auto *destination = output + size_t(row) * outputStride + outColumn;
        const auto *source = background + size_t(row - viewport.x) * composition.background.stride + backgroundColumn;
        size_t from = 0;
        for (size_t band = 0; band < bandCount; ++band) {
          const auto &covered = opaque[band].area;
          if (row < covered.x || row >= covered.x + covered.width) continue;
          const size_t first = size_t(dirtyBottom - covered.y - covered.height);
          if (from < first) std::memcpy(destination + from, source + from, (first - from) * sizeof(uint16_t));
          from = first + size_t(covered.height);
        }
        if (from < size_t(dirty.height)) {
          std::memcpy(destination + from, source + from, (size_t(dirty.height) - from) * sizeof(uint16_t));
        }
      }
    }
    for (size_t layerIndex = 0; layerIndex < composition.count; ++layerIndex) {
      const auto &layer = composition.layers[layerIndex];
      const auto patch = clipDeckRect(clipDeckRect(dirty, layer.area), layer.clip);
      if (!patch.width || !patch.height) continue;
      const auto *source = reinterpret_cast<const uint16_t *>(layer.pixels.data);
      const uint32_t sourceWidth = uint32_t(layer.pixels.width), sourceHeight = uint32_t(layer.pixels.height);
      const auto &area = layer.area;
      const auto &from = layer.sourceContent;
      const auto &to = layer.targetContent;
      const bool unchangedContent = !to.width || (from.x == to.x && from.y == to.y && from.width == to.width && from.height == to.height);
      const bool direct = uint32_t(area.width) == sourceHeight && uint32_t(area.height) == sourceWidth && unchangedContent;
      const int32_t bottom = patch.y + patch.height;
      const size_t first = width - bottom, count = size_t(patch.height);
      bool contiguous = true;
      for (size_t column = first; !direct && column < first + count; ++column) {
        const auto y = int32_t(width - 1 - column);
        const auto sourceY = sampleDeckAxis(y - area.y, sourceWidth, area.height, from.y, from.height, to.y, to.height);
        columns[column] = uint16_t(sourceWidth - 1 - sourceY);
        if (column > first) contiguous = contiguous && uint32_t(columns[column - 1]) + 1 == columns[column];
      }
      const size_t inputFirst = direct ? sourceWidth - uint32_t(bottom - area.y) : columns[first];
      const auto *map = contiguous ? nullptr : columns + first;
      const size_t corner = layer.alphaCorner;
      // The column map is ordered even with the piecewise warp. Locate the
      // alpha edges once per patch to keep mask reads out of the opaque rows.
      size_t middleStart = 0, middleEnd = count;
      if (corner) {
        if (map) {
          middleStart = std::lower_bound(map, map + count, corner) - map;
          middleEnd = std::lower_bound(map + middleStart, map + count, sourceWidth - corner) - map;
        } else {
          middleStart = inputFirst < corner ? std::min(count, corner - inputFirst) : 0;
          middleEnd = inputFirst < sourceWidth - corner ? std::min<size_t>(count, sourceWidth - corner - inputFirst) : 0;
        }
      }
      DeckCopyRun columnRuns[8];
      const size_t columnRunCount = patch.width >= 12 && (!layer.alpha || corner)
        ? planDeckCopyRuns(map, count, columnRuns) : 0;
      uint32_t previousOpaqueRow = UINT32_MAX;
      for (int32_t row = patch.x; row < patch.x + patch.width; ++row) {
        const auto sourceRow = direct ? uint32_t(row - area.x) : sampleDeckAxis(row - area.x, sourceHeight, area.width, from.x, from.width, to.x, to.width);
        auto *out = output + size_t(row) * outputStride + first;
        const auto *pixels = source + size_t(sourceRow) * layer.pixels.stride;
        const bool needAlpha = layer.alpha && (!corner || sourceRow < corner || sourceRow >= sourceHeight - corner);
        const auto *alpha = needAlpha ? layer.alpha + size_t(sourceRow) * sourceWidth : nullptr;
        if (!alpha && map && sourceRow == previousOpaqueRow) {
          // Enlarging a side card can select the same source row twice.
          // The previous opaque output already has the exact column mapping.
          std::memcpy(out, out - outputStride, count * sizeof(uint16_t));
          continue;
        }
        if (alpha && corner) {
          composeDeckSpan(out, pixels, alpha, map, inputFirst, middleStart);
          composeDeckSpan(out + middleStart, pixels, nullptr, map ? map + middleStart : nullptr,
                          inputFirst + middleStart, middleEnd - middleStart);
          composeDeckSpan(out + middleEnd, pixels, alpha, map ? map + middleEnd : nullptr,
                          inputFirst + middleEnd, count - middleEnd);
        } else if (!alpha && columnRunCount) {
          copyDeckRuns(out, pixels, columnRuns, columnRunCount);
        } else {
          composeDeckSpan(out, pixels, alpha, map, inputFirst, count);
        }
        previousOpaqueRow = !alpha && map ? sourceRow : UINT32_MAX;
      }
    }
  }
}

}}} // namespace nice_gfx::platform::detail
