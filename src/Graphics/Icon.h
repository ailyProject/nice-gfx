#pragma once
#include <stdint.h>

#ifndef NICE_GFX_ENABLE_ICON_RLE
#define NICE_GFX_ENABLE_ICON_RLE 1
#endif
#if NICE_GFX_ENABLE_ICON_RLE
#define NICE_GFX_ICON_RLE_VERSION 1
#define NICE_GFX_ICON_OUTLINE_VERSION 1
#endif

namespace nice_gfx {
// High bit indicates indexed RLE rows. Raw icon descriptors stay unchanged.
constexpr uint8_t IconRle4 = 0x84;
constexpr uint8_t IconOutline4 = 0x44; // Fitted contours decoded to A4 rows.

// Row-major mask, each row padded to whole bytes. Zero coverage is transparent.
// bitsPerPixel=4 uses high nibble first (0..15 coverage); 0/1 retains the legacy
// MSB-first binary mask. Bitmap may reside in PROGMEM; descriptor is const.
struct MonoIcon { const uint8_t *bitmap; uint16_t width, height, bytes; uint8_t bitsPerPixel; };
}
