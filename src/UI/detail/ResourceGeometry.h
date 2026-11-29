#pragma once
#include "../Compiled.h"
#include <algorithm>

namespace nice_gfx { namespace htmlui { namespace detail {

inline bool validNodeRect(Rect box) {
  return box.width >= 0 && box.height >= 0 && box.x >= INT16_MIN && box.y >= INT16_MIN &&
         int64_t(box.x) + box.width <= INT16_MAX && int64_t(box.y) + box.height <= INT16_MAX;
}

inline Rect contentBox(Rect box, const Style &style) {
  const int32_t left = style.paddingLeft + int32_t(style.borderWidth);
  const int32_t top = style.paddingTop + int32_t(style.borderWidth);
  const int32_t right = style.paddingRight + int32_t(style.borderWidth);
  const int32_t bottom = style.paddingBottom + int32_t(style.borderWidth);
  return {box.x + left, box.y + top, std::max<int32_t>(0, box.width - left - right),
          std::max<int32_t>(0, box.height - top - bottom)};
}

inline bool validGradient(const GradientDesc *gradient, Rect box) {
  if (!gradient) return true;
  if (!gradient->colors || gradient->dither > 1 ||
      reinterpret_cast<uintptr_t>(gradient->colors) % alignof(uint16_t)) return false;
  // The pixel loop uses 32-bit Q16 palette coordinates. Bound all four corners.
  constexpr int64_t limit = 255LL << 16;
  if (gradient->stepX < -limit || gradient->stepX > limit ||
      gradient->stepY < -limit || gradient->stepY > limit) return false;
  const int64_t x = std::max<int64_t>(0, int64_t(box.width) - 1) * gradient->stepX;
  const int64_t y = std::max<int64_t>(0, int64_t(box.height) - 1) * gradient->stepY;
  const int64_t origin = gradient->origin;
  const int64_t corners[] = {origin, origin + x, origin + y, origin + x + y};
  for (int64_t coordinate : corners)
    if (coordinate < -65536 || coordinate > limit + 65536) return false;
  return true;
}

inline bool pagerFits(const PageDesc &page, uint16_t index, Rect box) {
  const NodeDesc &node = page.nodes[index];
  const Rect content = contentBox(box, node.style);
  if (content.width <= 0) return false;
  if (!node.pager.indicatorHeight) return true;
  int32_t children = 0;
  for (uint16_t child = index + 1; child < page.count; ++child)
    if (page.nodes[child].parent == index) ++children;
  const int32_t dotsWidth = children * node.pager.dotSize + (children - 1) * node.pager.dotGap;
  return children > 0 && content.height > node.pager.indicatorHeight && dotsWidth <= content.width;
}

}}} // namespace nice_gfx::htmlui::detail
