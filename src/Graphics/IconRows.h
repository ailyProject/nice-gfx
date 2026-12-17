#pragma once

#include "Icon.h"
#include "IconOutline.h"
#include "../Fonts/FontStorage.h"
#include <string.h>

namespace nice_gfx { namespace detail {

inline bool packedIcon(const MonoIcon &icon) {
  return NICE_GFX_ENABLE_ICON_RLE && (icon.bitsPerPixel == IconRle4 || icon.bitsPerPixel == IconOutline4);
}

// Each row starts at a little-endian offset. A token carries 1..64 bytes:
// 00 literal, 10 transparent, 11 solid. Offsets address the entire stream.
inline uint16_t iconRowOffset(const MonoIcon &icon, uint16_t y) {
  if (y == icon.height) return icon.bytes;
  const uint16_t raw = (icon.width + 1) / 2 * icon.height;
  if (raw <= 255) return pgm_read_byte(icon.bitmap + y);
  const uint8_t *p = icon.bitmap + 2 * y;
  return uint16_t(pgm_read_byte(p)) | (uint16_t(pgm_read_byte(p + 1)) << 8);
}

inline bool decodeIconRow(const MonoIcon &icon, uint16_t y, uint8_t *out) {
  if (icon.bitsPerPixel == IconOutline4) return decodeIconOutlineRow(icon, y, out);

  const uint16_t stride = (icon.width + 1) / 2;
  const uint16_t directory = icon.height * (stride * icon.height <= 255 ? 1 : 2);
  if (y >= icon.height || stride > 64 || directory >= icon.bytes) return false;
  uint16_t at = iconRowOffset(icon, y);
  const uint16_t end = iconRowOffset(icon, y + 1);
  if (at < directory || end > icon.bytes || at >= end) return false;

  uint16_t x = 0;
  while (at < end) {
    const uint8_t token = pgm_read_byte(icon.bitmap + at++);
    const uint8_t len = (token & 63) + 1;
    if (x + len > stride) return false;
    if (token & 128) {
      if (out) memset(out + x, token & 64 ? 255 : 0, len);
    } else {
      if (token & 64 || len > end - at) return false;
      if (out) for (uint8_t i = 0; i < len; ++i)
        out[x + i] = pgm_read_byte(icon.bitmap + at + i);
      at += len;
    }
    x += len;
  }
  return x == stride;
}

inline bool validIcon(const MonoIcon &icon) {
  if (!icon.bitmap || !icon.width || !icon.height) return false;
  if (NICE_GFX_ENABLE_ICON_RLE && icon.bitsPerPixel == IconOutline4) return validIconOutline(icon);
  if (icon.width > 128 || icon.height > 128) return false;
  if (packedIcon(icon)) {
    for (uint16_t y = 0; y < icon.height; ++y)
      if (!decodeIconRow(icon, y, nullptr)) return false;
    return true;
  }
  if (icon.bitsPerPixel > 1 && icon.bitsPerPixel != 4) return false;
  const uint16_t stride = icon.bitsPerPixel == 4 ? (icon.width + 1) / 2 : (icon.width + 7) / 8;
  return icon.bytes == stride * icon.height;
}

} } // namespace nice_gfx::detail
