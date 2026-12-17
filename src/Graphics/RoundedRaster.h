#pragma once

#include <stdint.h>

namespace nice_gfx {
namespace detail {

// Restoring square root. The residual is useful for rounding at the edge.
template<class UInt>
inline uint32_t roundedRowExtent(uint32_t radius, uint32_t distance, uint32_t bias) {
  UInt residual = UInt(radius) * radius - bias + distance - UInt(distance) * distance;
  UInt root = 0;
  UInt bit = UInt(1) << (sizeof(UInt) * 8 - 2);
  while (bit > residual) bit >>= 2;
  while (bit) {
    if (residual >= root + bit) {
      residual -= root + bit;
      root = (root >> 1) + bit;
    } else {
      root >>= 1;
    }
    bit >>= 2;
  }
  // A sample (x,y) is inside when x*x + y*y - max(x,y) <= r*r - bias.
  // The root assumed max(x,y) == y. At most one more pixel fits at the side.
  return uint32_t(root + (residual >= root + distance));
}

// distance is the absolute row offset from the corner center, in [0,radius].
// Filled discs historically have a slightly narrower silhouette than corners.
inline uint32_t roundInset(uint32_t radius, uint32_t distance, bool disc = false) {
  if (!distance || distance > radius) return 0;
  const uint32_t bias = disc ? (radius + 1) / 2 : 1;
  const uint32_t extent = radius <= 65535
      ? roundedRowExtent<uint32_t>(radius, distance, bias)
      : roundedRowExtent<uint64_t>(radius, distance, bias);
  return radius - extent;
}

}  // namespace detail
}  // namespace nice_gfx
