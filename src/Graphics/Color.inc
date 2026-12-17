#include "../Core/Utf8.h"
#include "Raster.h"

uint16_t NICE_GFX::color565(uint8_t red, uint8_t green, uint8_t blue) {
  return uint16_t((uint16_t(red >> 3) << 11) | (uint16_t(green >> 2) << 5) | (blue >> 3));
}

uint32_t NICE_GFX::color24to16(uint32_t rgb) {
  return color565(uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb));
}

uint32_t NICE_GFX::color16to24(uint16_t pixel) {
  // Repeat the most significant bits in each channel to map white to 0xFFFFFF.
  const uint32_t red = pixel >> 11;
  const uint32_t green = (pixel >> 5) & 63;
  const uint32_t blue = pixel & 31;
  const uint32_t highBits = (red << 19) | (green << 10) | (blue << 3);
  return highBits | ((red >> 2) << 16) | ((green >> 4) << 8) | (blue >> 2);
}

uint8_t NICE_GFX::color16to8(uint16_t pixel) {
  const uint8_t red = pixel >> 13;
  const uint8_t green = (pixel >> 8) & 7;
  const uint8_t blue = (pixel >> 3) & 3;
  return uint8_t((red << 5) | (green << 2) | blue);
}

uint16_t NICE_GFX::color8to16(uint8_t pixel) {
  return nice_gfx::rgb332(pixel);
}

namespace {
uint8_t ditherOpacity(uint8_t opacity, uint8_t radius) {
  if (!radius) return opacity;
  const long offset = nice_gfx::platform::random(2L * radius + 1) - radius;
  const long value = opacity + offset;
  return uint8_t(value < 0 ? 0 : value > 255 ? 255 : value);
}
}

uint16_t NICE_GFX::alphaBlend(uint8_t opacity, uint16_t foreground, uint16_t background) {
  return fastBlend(opacity, foreground, background);
}

uint16_t NICE_GFX::alphaBlend(uint8_t opacity, uint16_t foreground, uint16_t background,
                              uint8_t dither) {
  return alphaBlend(ditherOpacity(opacity, dither), foreground, background);
}

uint32_t NICE_GFX::alphaBlend24(uint8_t opacity, uint32_t foreground, uint32_t background,
                                uint8_t dither) {
  // Each weighted sum fits in 16 bits. Red and blue share one multiply per color.
  const uint32_t weight = ditherOpacity(opacity, dither);
  const auto blend = [&](uint32_t mask) {
    return (((foreground & mask) * weight + (background & mask) * (256 - weight)) >> 8) & mask;
  };
  return blend(0xFF00FFu) | blend(0x00FF00u);
}

void NICE_GFX::invertDisplay(bool enabled) {
  if (_panel) _runtimeStatus = _panel->invert(enabled);
}

void NICE_GFX::setAttribute(uint8_t id, uint8_t value) {
  if (id == UTF8_SWITCH) {
    _utf8 = value != 0;
    decoderState = 0;
    decoderBuffer = 0;
  } else if (id == PSRAM_ENABLE) {
    _psram_enable = value && nice_gfx::platform::psramFound();
  }
}

uint8_t NICE_GFX::getAttribute(uint8_t id) {
  return (id == UTF8_SWITCH && _utf8) || (id == PSRAM_ENABLE && _psram_enable);
}

uint16_t NICE_GFX::decodeUTF8(uint8_t byteValue) {
  return _utf8 ? nice_gfx::utf8Byte(byteValue, decoderState, decoderBuffer) : byteValue;
}

uint16_t NICE_GFX::decodeUTF8(uint8_t *data, uint16_t *index, uint16_t remaining) {
  if (!data || !index || !remaining) return 0;
  return _utf8 ? nice_gfx::utf8Next(data, *index, remaining) : data[(*index)++];
}
