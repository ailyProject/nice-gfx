#pragma once

#include "../../../Display/Transport.h"
#include <algorithm>
#include <cstring>

namespace nice_gfx { namespace platform { namespace detail {

// A slow fallback for idle cache preparation when the hardware transpose
// cannot accept a pane's geometry. Small tiles keep both axes in cache.
inline void rotatePagerPaneRgb565(uint16_t *target,size_t pitch,PixelView source,const DirtyRect &band) {
  constexpr int32_t tile = 16;
  for (int32_t firstY=0;firstY<band.height;firstY+=tile) {
    const int32_t lastY = std::min(firstY+tile,band.height);
    for (int32_t firstX=0;firstX<band.width;firstX+=tile) {
      const int32_t lastX = std::min(firstX+tile,band.width);
      for (int32_t x=firstX;x<lastX;++x) {
        for (int32_t y=firstY;y<lastY;++y) {
          const auto *pixel=source.data+(size_t(band.y+y)*source.stride+size_t(x))*sizeof(uint16_t);
          uint16_t color;
          if (source.order==PixelOrder::Wire) color=uint16_t(uint16_t(pixel[0])<<8|pixel[1]);
          else std::memcpy(&color,pixel,sizeof(color));
          target[size_t(x)*pitch+size_t(band.height-1-y)]=color;
        }
      }
    }
  }
}

// Each cached pane is already clockwise rotated and contains exactly the
// same logical band. A logical horizontal scroll shifts whole physical rows.
// The caller has checked that every dirty rect is inside band and every pane
// addressed by those rows is an exact immutable source for this frame.
inline void composeRotatedPagerRgb565(uint16_t *target, size_t targetWidth,
                                     const uint16_t *const *panes, size_t paneStride,
                                     const DirtyRect &band, int32_t scrollX,
                                     const DirtyRect *damage, size_t count, size_t targetStride = 0) {
  if (!targetStride) targetStride = targetWidth;
  const size_t width = size_t(band.width);
  for (size_t i=0; i<count; ++i) {
    const auto &area = damage[i];
    size_t contentX = size_t(scrollX) + size_t(area.x - band.x);
    size_t remaining = size_t(area.width);
    const size_t sourceColumn = size_t(band.y + band.height - area.y - area.height);
    const size_t targetColumn = targetWidth - size_t(area.y + area.height);
    uint16_t *output = target + size_t(area.x) * targetStride + targetColumn;
    while (remaining) {
      const size_t sourceRow = contentX % width;
      const size_t rows = std::min(remaining, width - sourceRow);
      const auto *input = panes[contentX / width] + sourceRow * paneStride + sourceColumn;
      for (size_t row=0; row<rows; ++row) {
        std::memcpy(output + row * targetStride, input + row * paneStride, size_t(area.height) * sizeof(uint16_t));
      }
      contentX += rows;
      remaining -= rows;
      if (remaining) output += rows * targetStride;
    }
  }
}

}}}
