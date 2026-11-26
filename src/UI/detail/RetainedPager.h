#pragma once

#include "../../Core/Pixel.h"
#include "../../Display/Transport.h"

namespace nice_gfx { namespace htmlui { namespace detail {

struct RetainedPagerSpan {
  size_t pane, x, width;
};

// Panes are borrowed, opaque RGB565 images of the same pager body, in page
// order. The caller validates the ordinary paint state before using them. A
// rejected source or area leaves the destination untouched.
inline bool composeRetainedPager(const PixelView *panes, size_t paneCount, int32_t scrollX,
                                 const DirtyRect &viewport, const DirtyRect &area,
                                 uint16_t *pixels, size_t capacity, size_t stride, PixelOrder order) {
  if (!panes || !paneCount || scrollX < 0 || viewport.width <= 0 || viewport.height <= 0 ||
      area.width <= 0 || area.height <= 0 || area.x < viewport.x || area.y < viewport.y ||
      int64_t(area.x) + area.width > int64_t(viewport.x) + viewport.width ||
      int64_t(area.y) + area.height > int64_t(viewport.y) + viewport.height) return false;

  const size_t width = size_t(viewport.width);
  const size_t height = size_t(viewport.height);
  const size_t outputWidth = size_t(area.width);
  const size_t outputHeight = size_t(area.height);
  if (!pixels || capacity > SIZE_MAX / 2 || capacity < outputWidth || stride < outputWidth ||
      outputHeight - 1 > (capacity - outputWidth) / stride) return false;

  // Using the first visible content coordinate permits an arbitrary clipped
  // ROI and avoids multiplication by the number of pages.
  const size_t contentX = size_t(scrollX) + size_t(int64_t(area.x) - viewport.x);
  const size_t sourceY = size_t(int64_t(area.y) - viewport.y);
  const size_t sourceX = contentX % width;
  const size_t firstWidth = outputWidth < width - sourceX ? outputWidth : width - sourceX;
  const RetainedPagerSpan spans[2] = {
    {contentX / width, sourceX, firstWidth},
    {contentX / width + 1, 0, outputWidth - firstWidth},
  };
  const uintptr_t out = reinterpret_cast<uintptr_t>(pixels);
  const size_t outBytes = ((outputHeight - 1) * stride + outputWidth) * 2;
  if (out > UINTPTR_MAX - outBytes) return false;
  for (const auto &span : spans) {
    if (!span.width) continue;
    if (span.pane >= paneCount) return false;
    const PixelView &input = panes[span.pane];
    if (!input.valid() || input.width != width || input.height != height) return false;
    const uintptr_t in = reinterpret_cast<uintptr_t>(input.data);
    const size_t inBytes = ((height - 1) * input.stride + width) * 2;
    if (in > UINTPTR_MAX - inBytes || (in < out + outBytes && out < in + inBytes)) return false;
  }

  size_t targetX = 0;
  auto *destination = reinterpret_cast<uint8_t *>(pixels);
  for (const auto &span : spans) {
    if (!span.width) continue;
    const PixelView &input = panes[span.pane];
    const auto *source = input.data + (sourceY * input.stride + span.x) * 2;
    auto *target = destination + targetX * 2;
    const bool sameOrder = input.order == order;
    if (span.width == stride && span.width == input.stride) {
      const size_t count = span.width * outputHeight;
      if (sameOrder) memcpy(target, source, count * 2);
      else copyPixels(target, source, count, PixelOrder::Native);
    } else {
      // The byte swap is symmetric for Native565 and Wire565. Whole spans in
      // the same representation use the platform's ordinary bulk memcpy.
      for (size_t y = 0; y < outputHeight; ++y) {
        const auto *src = source + y * input.stride * 2;
        auto *dst = target + y * stride * 2;
        if (sameOrder) memcpy(dst, src, span.width * 2);
        else copyPixels(dst, src, span.width, PixelOrder::Native);
      }
    }
    targetX += span.width;
  }
  return true;
}

}}}
