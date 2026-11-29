#pragma once
#include <stdint.h>

namespace nice_gfx { namespace rgb565 {

#if defined(__GNUC__)
#define NICE_GFX_RGB565_BLEND_INLINE inline __attribute__((always_inline))
#else
#define NICE_GFX_RGB565_BLEND_INLINE inline
#endif

// A rounded 5/6-bit channel numerator is at most 63 * 255 + 127.
// This identity is exact over that range, using only 32-bit adds and shifts.
NICE_GFX_RGB565_BLEND_INLINE uint32_t divide255(uint32_t numerator) {
  return (numerator + 1u + (numerator >> 8)) >> 8;
}

// Blend native RGB565 words, rounding each channel independently.
NICE_GFX_RGB565_BLEND_INLINE uint16_t color(uint16_t foreground, uint16_t background, uint8_t alpha) {
  const uint32_t inverse = 255u - alpha;
  const uint32_t r = divide255((foreground >> 11) * alpha + (background >> 11) * inverse + 127u);
  const uint32_t g = divide255(((foreground >> 5) & 63u) * alpha + ((background >> 5) & 63u) * inverse + 127u);
  const uint32_t b = divide255((foreground & 31u) * alpha + (background & 31u) * inverse + 127u);
  return uint16_t((r << 11) | (g << 5) | b);
}

#undef NICE_GFX_RGB565_BLEND_INLINE

} } // namespace nice_gfx::rgb565
