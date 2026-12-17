// Link with Graphics/Gfx.cpp, Graphics/Sprite.cpp, Display/BacklightOutput.cpp
// and Fonts/Mono/GFX_Font_GfxMonoLatin16.cpp using -Itests/Graphics/stubs -Isrc.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "Graphics/Sprite.h"

namespace {
using nice_gfx::PixelOrder;
using nice_gfx::PixelView;
using nice_gfx::Status;

// Check what the panel receives, including row stride, pixel order and window bounds.
struct Screen : nice_gfx::Backend {
  static constexpr int columns = 2 * nice_gfx::pixelBufferPixels + 15;
  uint16_t buffer[9][columns] = {};
  int x = 0, y = 0, left = 0, right = -1, bottom = -1;
  bool fail = false;
  int starts = 0, finishes = 0;
  Status begin() override { return Status::Ok; }
  void end() override {}
  bool ready() const override { return true; }
  uint16_t width() const override { return columns; }
  uint16_t height() const override { return 9; }
  uint8_t rotation() const override { return 0; }
  Status setRotation(uint8_t) override { return Status::Unsupported; }
  Status status() const override { return fail ? Status::IoError : Status::Ok; }
  Status beginWrite() override { ++starts; return status(); }
  Status finish() override { ++finishes; return Status::Ok; }
  Status readRect(int32_t x, int32_t y, size_t w, size_t h, uint16_t *out) override {
    assert(x >= 0 && y >= 0 && x + w <= width() && y + h <= height());
    if (fail) return Status::IoError;
    for (size_t row = 0; row < h; ++row) {
      std::memcpy(out + row * w, &buffer[y + row][x], w * sizeof(uint16_t));
    }
    return Status::Ok;
  }
  Status window(int32_t x0, int32_t y0, int32_t x1, int32_t y1) override {
    assert(0 <= x0 && x0 <= x1 && x1 < width());
    assert(0 <= y0 && y0 <= y1 && y1 < height());
    x = left = x0;
    y = y0;
    right = x1;
    bottom = y1;
    return Status::Ok;
  }
  void put(uint16_t color) {
    assert(x <= right && y <= bottom);
    buffer[y][x] = color;
    if (++x > right) { x = left; ++y; }
  }
  Status fill(uint16_t color, uint32_t count) override {
    if (!fail) while (count--) put(color);
    return status();
  }
  Status pixels(PixelView view, bool) override {
    assert(view.valid());
    if (fail) return Status::IoError;
    for (size_t row = 0; row < view.height; ++row) {
      for (size_t col = 0; col < view.width; ++col) {
        const auto *p = view.data + 2 * (row * view.stride + col);
        uint16_t color;
        if (view.order == PixelOrder::Wire) color = uint16_t((p[0] << 8) | p[1]);
        else std::memcpy(&color, p, sizeof(color));
        put(color);
      }
    }
    return Status::Ok;
  }
};

struct Display : NICE_GFX {
  explicit Display(Screen &screen) : NICE_GFX(screen) { assert(beginChecked() == Status::Ok); }
};

// Draw red at each color depth. The stored byte/index differs from the drawing color.
struct Format { int bits; uint16_t ink, raw; };
constexpr Format formats[] = {{1, 1, 1}, {4, 12, 12}, {8, GFX_RED, 0xE0}, {16, GFX_RED, GFX_RED}};

void setupSprite(GFX_Sprite &s, Format f) {
  s.setColorDepth(f.bits);
  assert(s.createSprite(11, 5, 2));
  assert(s.created() && s.getColorDepth() == f.bits);
  if (f.bits == 1) s.setBitmapColor(GFX_RED, GFX_BLACK);
  if (f.bits == 4) s.setPaletteColor(f.raw, GFX_RED);
}

void checkStorage(Format f) {
  GFX_Sprite s(nullptr);
  assert(s.present() == Status::NotInitialized);
  assert(!s.createSprite(0, 3) && !s.createSprite(3, -1));
  assert(!s.frameBuffer(2) && !s.created());
  setupSprite(s, f);
  auto *front = static_cast<uint8_t *>(s.getPointer());
  s.drawPixel(10, 1, f.ink);
  assert(s.readPixelValue(10, 1) == f.raw && s.readPixel(10, 1) == GFX_RED);
  assert(s.readPixel(0, 2) == 0);
  if (f.bits == 1) assert(front[3] == 0x20);
  if (f.bits == 4) assert(front[11] == 0xC0);
  if (f.bits == 8) assert(front[21] == 0xE0);
  if (f.bits == 16) assert(front[42] == 0xF8 && front[43] == 0);

  void *back = s.frameBuffer(2);
  assert(back && back != front && s.getPointer() == front && s.readPixel(10, 1) == 0);
  s.setViewport(2, 1, 7, 3);
  s.fillRect(-1, -1, INT32_MAX, INT32_MAX, f.ink);
  assert(s.readPixel(0, 0) == GFX_RED && s.readPixelValue(7, 0) == 0xFF);
  s.drawPixel(INT32_MAX, INT32_MAX, 0);
  s.resetViewport();
  for (int y = 0; y < 5; ++y)
    for (int x = 0; x < 11; ++x)
      assert(s.readPixelValue(x, y) == ((x >= 2 && x <= 8 && y >= 1 && y <= 3) ? f.raw : 0));
  assert(s.frameBuffer(1) == front && s.readPixel(10, 1) == GFX_RED && s.readPixel(2, 1) == 0);
  s.deleteSprite();
  assert(!s.created() && !s.getPointer() && s.width() == 0 && s.height() == 0);
  s.pushColor(f.ink);
  assert(!s.pushToSprite(nullptr, 0, 0));
}

void checkScrollAndWindow(Format f) {
  GFX_Sprite s(nullptr);
  setupSprite(s, f);
  // Compare overlapping moves against the original pattern, independent of copy order.
  const auto marked = [](int x, int y) { return (x * 3 + y) % 5 < 2; };
  s.setScrollRect(1, 1, 9, 3, 0);
  for (int dx : {-9, -1, 0, 1, 2}) for (int dy : {-1, 0, 1, 3}) {
    for (int y = 0; y < 5; ++y)
      for (int x = 0; x < 11; ++x) s.drawPixel(x, y, marked(x, y) ? f.ink : 0);
    s.scroll(dx, dy);
    const auto inside = [](int x, int y) { return x >= 1 && x < 10 && y >= 1 && y < 4; };
    for (int y = 0; y < 5; ++y) for (int x = 0; x < 11; ++x) {
      const bool on = inside(x, y) ? inside(x - dx, y - dy) && marked(x - dx, y - dy) : marked(x, y);
      assert(s.readPixelValue(x, y) == (on ? f.raw : 0));
    }
  }
  s.fillSprite(0);
  s.setViewport(3, 1, 5, 3);
  s.setWindow(3, 2, 1, 1);
  s.pushColor(f.ink, 8);  // One full cycle and two pixels.
  s.pushColor(0);
  s.setWindow(7, 0, 9, 1);
  s.pushColor(0, 10);
  s.resetViewport();
  for (int y = 0; y < 5; ++y) for (int x = 0; x < 11; ++x) {
    const bool on = x >= 4 && x <= 6 && y >= 2 && y <= 3 && !(x == 6 && y == 2);
    assert(s.readPixelValue(x, y) == (on ? f.raw : 0));
  }
}

void checkTransfer(Format f) {
  Screen screen;
  Display display(screen);
  GFX_Sprite source(&display), target(nullptr);
  setupSprite(source, f);
  setupSprite(target, f);
  source.drawPixel(3, 1, f.ink);
  source.drawPixel(8, 3, f.ink);
  target.setViewport(2, 1, 6, 3);
  target.setSwapBytes(true);
  assert(source.pushToSprite(&target, -3, -1));
  assert(target.readPixel(0, 0) == GFX_RED && target.readPixel(5, 2) == GFX_RED);
  assert(target.readPixel(1, 0) == GFX_BLACK);
  target.drawPixel(1, 0, f.ink);
  target.drawPixel(0, 0, 0);
  if (f.bits != 4) {
    assert(source.pushToSprite(&target, -3, -1, GFX_BLACK));
    assert(target.readPixel(0, 0) == GFX_RED && target.readPixel(1, 0) == GFX_RED);
  }
  assert(target.getSwapBytes());

  display.setSwapBytes(true);
  display.setViewport(2, 2, 6, 3);
  screen.buffer[2][3] = GFX_BLUE;
  source.pushSprite(-3, -1, 0);
  assert(screen.buffer[2][2] == GFX_RED && screen.buffer[4][7] == GFX_RED);
  assert(screen.buffer[2][3] == GFX_BLUE && display.getSwapBytes());
  screen.buffer[4][7] = 0;
  assert(source.pushSprite(0, 0, 3, 1, 6, 3));
  assert(screen.buffer[4][7] == GFX_RED && screen.buffer[2][3] == 0);
  assert(!source.pushSprite(0, 0, 11, 0, 1, 1));
  screen.fail = true;
  assert(!source.pushSprite(0, 0, 3, 1, 6, 3));
  assert(display.lastError() == Status::IoError);
}

void checkImports() {
  GFX_Sprite colorspace(nullptr);
  for (unsigned i = 0; i < 256; ++i) {
    const unsigned blue[] = {0, 11, 21, 31};
    const uint16_t expanded = colorspace.color8to16(i);
    assert(colorspace.color16to8(expanded) == i);
    assert((expanded & 31) == blue[i & 3]);
    assert(((expanded >> 5) & 63) == ((i >> 2) & 7) * 9);
    assert((expanded >> 11) == ((i >> 5) * 31 + 3) / 7);
  }
  uint16_t colors[] = {GFX_BLACK, GFX_GREEN, GFX_RED, GFX_WHITE, GFX_BLUE, GFX_CYAN};
  for (int bits : {8, 16}) {
    GFX_Sprite s(nullptr);
    s.setColorDepth(bits);
    assert(s.createSprite(5, 3));
    s.setSwapBytes(true);
    s.pushImage(-1, 1, 3, 2, colors);
    assert(s.readPixel(0, 1) == GFX_GREEN && s.readPixel(1, 1) == GFX_RED);
    assert(s.readPixel(0, 2) == GFX_BLUE && s.readPixel(1, 2) == GFX_CYAN);
    assert(colors[1] == GFX_GREEN && colors[2] == GFX_RED);
  }

  GFX_Sprite src(nullptr), dst(nullptr);
  dst.setColorDepth(8);
  assert(src.createSprite(3, 2) && dst.createSprite(3, 2));
  src.setSwapBytes(true);
  src.pushImage(0, 0, 3, 2, colors);
  dst.fillSprite(GFX_RED);
  assert(src.pushToSprite(&dst, 0, 0, GFX_BLACK));
  assert(dst.readPixel(0, 0) == GFX_RED && dst.readPixel(1, 0) == GFX_GREEN);
  assert(dst.readPixel(2, 1) == GFX_CYAN);
  assert(!dst.pushToSprite(&src, 0, 0));
}

void checkLongRows(Format f) {
  Screen screen;
  Display display(screen);
  GFX_Sprite sprite(&display);
  constexpr int width = Screen::columns;
  sprite.setColorDepth(f.bits);
  assert(sprite.createSprite(width, 3));
  if (f.bits == 1) sprite.setBitmapColor(GFX_RED, 0);
  if (f.bits == 4) sprite.setPaletteColor(f.raw, GFX_RED);
  sprite.fillSprite(f.ink);
  sprite.drawPixel(nice_gfx::pixelBufferPixels, 0, 0);
  sprite.scroll(3, 1);
  // The non-byte-aligned shift and the hole cross separate transfer batches.
  sprite.pushSprite(0, 0);
  for (int x = 0; x < width; ++x) {
    const bool gap = x < 3 || x == int(nice_gfx::pixelBufferPixels) + 3;
    assert(screen.buffer[0][x] == 0);
    assert(screen.buffer[1][x] == (gap ? 0 : GFX_RED));
    assert(screen.buffer[2][x] == (x < 3 ? 0 : GFX_RED));
  }
  display.setPivot(sprite.getPivotX(), sprite.getPivotY() + 4);
  assert(sprite.pushRotated(360, GFX_BLACK));
  for (int x = 0; x < width; ++x)
    assert(screen.buffer[1][x] == screen.buffer[5][x] && screen.buffer[2][x] == screen.buffer[6][x]);
}

void checkPanelTransfers() {
  Screen screen;
  Display display(screen);
  display.setViewport(2, 3, 3, 2);
  display.setSwapBytes(true);
  uint16_t data[] = {0, GFX_RED, GFX_BLUE, GFX_GREEN, 0, GFX_WHITE, GFX_RED, GFX_BLACK};
  const uint16_t *rom = data;
  display.pushImage(-1, 0, 4, 2, rom);
  assert(screen.buffer[3][2] == GFX_RED && screen.buffer[4][4] == GFX_BLACK);
  uint16_t wire[8] = {0x1234};
  display.readRect(-1, 0, 4, 2, wire);
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(wire);
  assert(wire[0] == 0x1234 && bytes[2] == 0xf8 && bytes[3] == 0);
  uint8_t rgb[24] = {42};
  display.readRectRGB(-1, 0, 4, 2, rgb);
  assert(rgb[0] == 42 && rgb[3] == 255 && rgb[4] == 0 && rgb[5] == 0);
  assert(rgb[15] == 255 && rgb[16] == 255 && rgb[17] == 255);
  display.fillScreen(GFX_CYAN);
  display.pushImage(-1, 0, 4, 2, rom, GFX_RED);
  assert(screen.buffer[3][2] == GFX_CYAN && screen.buffer[4][3] == GFX_CYAN);
  assert(screen.buffer[3][4] == GFX_GREEN && screen.buffer[4][4] == GFX_BLACK);
  display.pushRect(-1, 0, 4, 2, wire);
  assert(display.getSwapBytes() && screen.buffer[3][2] == GFX_RED);
  display.fillScreen(GFX_CYAN);
  uint8_t mask[] = {0x40, 0x30};
  display.pushMaskedImage(-1, 0, 4, 2, data, mask);
  assert(screen.buffer[3][2] == GFX_RED && screen.buffer[3][3] == GFX_CYAN);
  assert(screen.buffer[4][2] == GFX_CYAN && screen.buffer[4][3] == GFX_RED);
  display.setSwapBytes(false);
  display.pushImage(-1, 0, 4, 2, wire, GFX_WHITE);
  assert(screen.buffer[3][3] == GFX_BLUE && screen.buffer[4][2] == GFX_CYAN);
  const uint8_t indices[] = {0x03, 0xe0, 0x1c, 0, 0, 0xff, 0x03, 0};
  display.pushImage(-1, 0, 4, 2, indices, true);
  assert(screen.buffer[3][2] == GFX_RED && screen.buffer[4][3] == GFX_BLUE);

  display.startWrite();
  display.startWrite();
  display.drawLine(0, 0, 2, 1, GFX_WHITE);
  const int before = screen.finishes;
  display.endWrite();
  assert(screen.finishes == before);
  display.endWrite();
  assert(screen.finishes == before + 1 && screen.starts == screen.finishes);
  screen.fail = true;
  display.fillRect(0, 0, 3, 2, 0);
  assert(display.lastError() == Status::IoError && screen.buffer[3][2] == GFX_WHITE);
  screen.fail = false;
  display.fillRect(0, 0, 3, 2, 0);
  assert(display.lastError() == Status::Ok && screen.buffer[3][2] == 0);
}

void checkRotation() {
  GFX_Sprite mono(nullptr);
  mono.setColorDepth(1);
  assert(mono.createSprite(11, 5));
  mono.drawPixel(10, 0, 1);
  const int corners[][2] = {{10, 0}, {0, 0}, {0, 4}, {4, 10}};
  for (int r = 0; r < 4; ++r) {
    mono.setRotation(r);
    assert(mono.width() == (r & 1 ? 5 : 11) && mono.height() == (r & 1 ? 11 : 5));
    assert(mono.readPixelValue(corners[r][0], corners[r][1]) == 1);
  }
  mono.setRotation(1);
  mono.fillRect(1, 1, 2, 3, 1);
  mono.setRotation(0);
  assert(mono.readPixelValue(7, 1) == 1 && mono.readPixelValue(9, 2) == 1);
  assert(mono.readPixelValue(6, 1) == 0 && mono.readPixelValue(9, 3) == 0);

  Screen screen;
  Display display(screen);
  GFX_Sprite arm(&display), target(nullptr);
  assert(arm.createSprite(3, 2) && target.createSprite(7, 7));
  arm.setPivot(1, 0);
  target.setPivot(3, 3);
  display.setPivot(3, 3);
  arm.drawPixel(0, 0, GFX_RED);
  arm.drawPixel(2, 1, GFX_GREEN);
  target.fillSprite(GFX_BLUE);
  assert(arm.pushRotated(&target, 90));
  assert(target.readPixel(3, 2) == GFX_RED && target.readPixel(2, 4) == GFX_GREEN);
  assert(target.readPixel(3, 3) == GFX_BLACK && target.readPixel(4, 3) == GFX_BLUE);
  screen.buffer[3][3] = GFX_BLUE;
  assert(arm.pushRotated(90, GFX_BLACK));
  assert(screen.buffer[2][3] == GFX_RED && screen.buffer[4][2] == GFX_GREEN);
  assert(screen.buffer[3][3] == GFX_BLUE);
  assert(!arm.pushRotated(&arm, 90) && !arm.pushRotated(nullptr, 90));
}
}  // namespace

int main() {
  for (Format f : formats) {
    checkStorage(f);
    checkScrollAndWindow(f);
    checkTransfer(f);
    checkLongRows(f);
  }
  checkImports();
  checkPanelTransfers();
  checkRotation();
  std::puts("Sprite tests passed");
}
