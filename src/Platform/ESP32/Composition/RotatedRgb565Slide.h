#pragma once

#include "../../../Display/Transport.h"
#include <algorithm>
#include <cstring>

namespace nice_gfx { namespace platform { namespace detail {

// The caller certifies the complete non-overlapping slice map, its borrowed
// physical source images, and every declared logical damage rectangle.
inline void composeRotatedSlide565(uint16_t *output, size_t stride, const uint16_t *const *sources,
                                   const CachedSlideSlice *slices, size_t sliceCount,
                                   const DirtyRect *damage, size_t damageCount,
                                   size_t outputStride = 0) {
  if (!outputStride) outputStride = stride;
  for (size_t i = 0; i < damageCount; ++i) {
    const auto &dirty = damage[i];
    for (size_t j = 0; j < sliceCount; ++j) {
      const auto &slice = slices[j];
      const auto &area = slice.area;
      const int32_t left = std::max(area.x, dirty.x), right = std::min(area.x + area.width, dirty.x + dirty.width);
      const int32_t top = std::max(area.y, dirty.y), bottom = std::min(area.y + area.height, dirty.y + dirty.height);
      if (right <= left || bottom <= top) continue;
      const size_t outColumn = stride - bottom;
      const size_t inColumn = stride - (slice.sourceY + bottom - area.y);
      const size_t inRow = size_t(slice.sourceX + left - area.x);
      const size_t bytes = size_t(bottom - top) * sizeof(uint16_t);
      const auto *source = sources[slice.source];
      for (size_t row = 0; row < size_t(right - left); ++row) {
        std::memcpy(output + (size_t(left) + row) * outputStride + outColumn,
                    source + (inRow + row) * stride + inColumn, bytes);
      }
    }
  }
}

}}}
