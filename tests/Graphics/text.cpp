// Use the same host sources and include paths as sprite.cpp.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "Graphics/Sprite.h"

namespace {
// A single sparse glyph makes the exact ink and padding extents observable.
constexpr uint16_t codes[] = {'A'};
constexpr uint8_t rows[] = {0x40, 0xE0, 0xA0};
constexpr nice_gfx::MonoFont tiny = {rows, codes, 1, 3, 3, 2, nullptr, 1};

void checkAnchors() {
  GFX_Sprite canvas(nullptr);
  assert(canvas.createSprite(25, 25));
  canvas.setFont(tiny);
  canvas.setAntialiasing(false);
  canvas.setTextPadding(8);
  canvas.setCursor(2, 4);
  const int anchorsX[] = {12, 11, 9};
  const int anchorsY[] = {12, 11, 9, 10};
  const int padLeft[] = {0, 2, 5}, padRight[] = {5, 2, 0};
  for (int datum = TL_DATUM; datum <= R_BASELINE; ++datum) {
    canvas.setTextDatum(datum);
    const int left = anchorsX[datum % 3], top = anchorsY[datum / 3];
    for (int opaque = 0; opaque < 2; ++opaque) {
      canvas.fillSprite(GFX_BLUE);
      if (opaque) canvas.setTextColor(GFX_RED, GFX_GREEN);
      else canvas.setTextColor(GFX_RED);
      assert(canvas.drawString("A", 12, 12) == 3);
      for (int y = 0; y < 25; ++y) for (int x = 0; x < 25; ++x) {
        uint16_t expected = GFX_BLUE;
        if (y >= top && y < top + 3) {
          if (opaque && x >= left - padLeft[datum % 3] && x < left + 3 + padRight[datum % 3])
            expected = GFX_GREEN;
          if (x >= left && x < left + 3 && (rows[y - top] & (0x80 >> (x - left))))
            expected = GFX_RED;
        }
        assert(canvas.readPixel(x, y) == expected);
      }
    }
  }
  assert(canvas.getCursorX() == 2 && canvas.getCursorY() == 4);
  canvas.fillSprite(GFX_BLUE);
  canvas.setTextSize(2);
  canvas.setTextPadding(0);
  canvas.setViewport(4, 5, 14, 12);
  canvas.setTextDatum(C_BASELINE);
  assert(canvas.drawString(String("A"), 7, 6) == 6);
  assert(canvas.readPixel(6, 2) == GFX_RED && canvas.readPixel(5, 2) == GFX_GREEN);
  canvas.setTextDatum(BR_DATUM);
  canvas.setTextPadding(UINT16_MAX);
  assert(canvas.drawString("A", INT32_MIN, INT32_MIN) == 6);
  assert(canvas.drawString("AA", INT32_MAX, INT32_MAX) == 12);
  assert(canvas.readPixel(6, 2) == GFX_RED);
  canvas.setTextDatum(TL_DATUM);
  canvas.setTextPadding(0);
  const String longLine(6000, 'A');
  assert(canvas.textWidth(longLine) == INT16_MAX);
  assert(canvas.drawString(longLine, 0, 0) == INT16_MAX);
  assert(canvas.drawString(nullptr, 0, 0) == 0);
  canvas.setFont(nullptr);
  assert(canvas.drawString("A", 0, 0) == 0);
}

void checkUtf8() {
  GFX_Sprite canvas(nullptr);
  assert(canvas.createSprite(32, 8));
  canvas.setFont(tiny);
  canvas.setTextColor(GFX_WHITE, GFX_BLACK);
  static const nice_gfx::InlineGlyphProvider icons = {
    [](uint32_t code) -> int16_t { return code == 0x1F680 ? 1 : code == 0xFE0F ? -1 : 0; },
    [](NICE_GFX &g, int16_t id, int32_t x, int32_t y, int16_t side) {
      assert(id == 1 && side == 3);
      g.fillRect(x, y, side, side, GFX_RED);
    }
  };
  const char *label = "A\xF0\x9F\x9A\x80\xEF\xB8\x8F" "A";
  NICE_GFX::setInlineGlyphProvider(&icons);
  assert(canvas.decodeUTF8(0xE4) == 0);
  assert(canvas.textWidth(label) == 9);
  assert(canvas.drawString(label, 1, 1) == 9);
  assert(canvas.readPixel(4, 1) == GFX_RED && canvas.readPixel(8, 1) == GFX_WHITE);
  assert(canvas.decodeUTF8(0xB8) == 0 && canvas.decodeUTF8(0x80) == 0x4E00);
  NICE_GFX::setInlineGlyphProvider(nullptr);
  canvas.setAttribute(UTF8_SWITCH, 0);
  assert(canvas.textWidth(label) == 27);
}

void checkNumbers() {
  // Store each ASCII value as a seven-pixel glyph. Recover the characters
  // from actual raster output independently of the formatter under test.
  uint8_t pixels[95];
  for (unsigned i = 0; i < sizeof(pixels); ++i) pixels[i] = uint8_t((i + 32) << 1);
  const nice_gfx::MonoFont ascii = {pixels, nullptr, 95, 7, 1, 1, nullptr, 1};
  GFX_Sprite canvas(nullptr);
  assert(canvas.createSprite(160, 1));
  canvas.setFont(ascii);
  canvas.setAntialiasing(false);
  canvas.setTextColor(GFX_WHITE, GFX_BLACK);
  const auto expect = [&](int width, const char *expected) {
    assert(width == int(strlen(expected)) * 7);
    for (int x = 0; x < width; ++x) {
      const bool on = expected[x / 7] & (0x40 >> (x % 7));
      assert(canvas.readPixel(x, 0) == (on ? GFX_WHITE : GFX_BLACK));
    }
    canvas.fillSprite(GFX_BLUE);
  };
  expect(canvas.drawNumber(LONG_MIN, 0, 0), sizeof(long) == 4 ? "-2147483648" : "-9223372036854775808");
  expect(canvas.drawNumber(LONG_MAX, 0, 0), sizeof(long) == 4 ? "2147483647" : "9223372036854775807");
  expect(canvas.drawFloat(float(LONG_MIN), 0, 0, 0), sizeof(long) == 4 ? "-2147483648" : "-9223372036854775808");
  expect(canvas.drawFloat(-float(LONG_MIN), 0, 0, 0), "...");
  const struct { float value; uint8_t digits; const char *text; } cases[] = {
    {0, 0, "0"}, {-0.5f, 0, "0"}, {-2.5f, 0, "-3"}, {-0.005f, 2, "0.00"},
    {-0.006f, 2, "-0.01"}, {9.999f, 2, "10.00"}, {3.125f, 2, "3.13"},
    {-12.75f, 2, "-12.75"}, {0.125f, 4, "0.1250"}, {0.25f, 255, "0.2500000"},
    {123.625f, 7, "123.62500"}, {12345678.0f, 7, "12345678.0"},
    {2147483648.0f, 1, "..."}, {1.0e30f, 0, "..."}, {NAN, 1, "..."},
    {INFINITY, 0, "..."}, {-INFINITY, 7, "..."}
  };
  for (const auto &c : cases) expect(canvas.drawFloat(c.value, c.digits, 0, 0), c.text);
}
}  // namespace

int main() {
  checkAnchors();
  checkUtf8();
  checkNumbers();
  std::puts("Text tests passed");
}
