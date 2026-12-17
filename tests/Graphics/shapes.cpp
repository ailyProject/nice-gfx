// Host test. Use the same sources and include paths as sprite.cpp.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include "Graphics/Sprite.h"
#include "Graphics/TileCanvas.h"

namespace {
constexpr uint16_t ink = 0xd235, paper = 0x3535;

// Hand-specified silhouettes catch regressions shared by both rendering sinks.
void expect(GFX_Sprite &canvas, std::initializer_list<const char *> rows) {
  assert(rows.size() == size_t(canvas.height()));
  int y = 0;
  for (const char *row : rows) {
    assert(std::strlen(row) == size_t(canvas.width()));
    for (int x = 0; x < canvas.width(); ++x) {
      const uint16_t actual = canvas.readPixel(x, y);
      const uint16_t expected = row[x] == '#' ? ink : 0;
      if (actual != expected)
        std::fprintf(stderr, "Row %s at (%d,%d) expected %04x, got %04x\n", row, x, y, expected, actual);
      assert(actual == expected);
    }
    ++y;
  }
  canvas.fillScreen(0);
}

void silhouettes() {
  GFX_Sprite c(nullptr);
  assert(c.createSprite(9, 7));
  c.drawCircle(4, 3, 3, ink);
  expect(c, {"...###...", "..#...#..", ".#.....#.", ".#.....#.", ".#.....#.", "..#...#..", "...###..."});
  c.fillCircle(4, 3, 3, ink);
  expect(c, {"...###...", "..#####..", ".#######.", ".#######.", ".#######.", "..#####..", "...###..."});
  c.drawCircleHelper(4, 3, 3, 1 | 4, ink);
  expect(c, {"...#.....", "..#......", ".#.......", ".........", ".......#.", "......#..", ".....#..."});
  c.fillCircleHelper(3, 3, 3, 1, 2, ink);
  expect(c, {".........", ".........", ".........", ".........", "#########", ".#######.", "..#####.."});
  c.drawEllipse(4, 3, 4, 2, ink);
  expect(c, {".........", "..#####..", ".#.....#.", "#.......#", ".#.....#.", "..#####..", "........."});
  c.fillEllipse(4, 3, 4, 2, ink);
  expect(c, {".........", "..#####..", ".#######.", "#########", ".#######.", "..#####..", "........."});
  c.drawRect(1, 1, 7, 5, ink);
  expect(c, {".........", ".#######.", ".#.....#.", ".#.....#.", ".#.....#.", ".#######.", "........."});
  c.drawRoundRect(0, 0, 9, 7, 2, ink);
  expect(c, {".#######.", "#.......#", "#.......#", "#.......#", "#.......#", "#.......#", ".#######."});
  c.fillRoundRect(0, 0, 9, 7, 2, ink);
  expect(c, {".#######.", "#########", "#########", "#########", "#########", "#########", ".#######."});
  c.drawTriangle(1, 1, 7, 1, 4, 4, ink);
  expect(c, {".........", ".#######.", "..#...#..", "...#.#...", "....#....", ".........", "........."});

  const int x[] = {4, 8, 1}, y[] = {0, 4, 6};
  int order[] = {0, 1, 2};
  do {
    const int a = order[0], b = order[1], d = order[2];
    c.fillTriangle(x[a], y[a], x[b], y[b], x[d], y[d], ink);
    expect(c, {"....#....", "....##...", "...####..", "...#####.", "..#######", "..####...", ".#......."});
  } while (std::next_permutation(order, order + 3));
  c.fillTriangle(8, 0, 2, 0, 5, 0, ink);
  c.fillTriangle(3, 2, 3, 5, 3, 4, ink);
  c.fillCircle(6, 6, 0, ink);
  c.drawRect(0, 1, 0, 7, ink);
  c.fillRoundRect(0, 0, -1, 4, 2, ink);
  expect(c, {"..#######", ".........", "...#.....", "...#.....", "...#.....", "...#.....", "......#.."});
}

constexpr uint8_t bitmap[] = {0xff, 0xff, 0xa6, 0xd5, 0x19, 0x27, 0x7e, 0x98};

void packedBitmaps() {
  GFX_Sprite c(nullptr);
  assert(c.createSprite(16, 6));
  for (bool xbm : {false, true}) for (bool opaque : {false, true}) {
    c.fillScreen(paper);
    c.setViewport(2, 1, 12, 4);
    // Skip a complete source row and three bits, leaving padding visible.
    if (xbm) {
      if (opaque) c.drawXBitmap(-3, -1, bitmap, 13, 4, ink, GFX_BLUE);
      else c.drawXBitmap(-3, -1, bitmap, 13, 4, ink);
    } else {
      if (opaque) c.drawBitmap(-3, -1, bitmap, 13, 4, ink, GFX_BLUE);
      else c.drawBitmap(-3, -1, bitmap, 13, 4, ink);
    }
    c.resetViewport();
    for (int y = 0; y < 6; ++y) for (int x = 0; x < 16; ++x) {
      uint16_t expected = paper;
      if (x >= 2 && x < 12 && y >= 1 && y < 4) {
        const int bit = x + 1;
        const int shift = xbm ? bit % 8 : 7 - bit % 8;
        if ((bitmap[2*y + bit/8] >> shift) & 1) expected = ink;
        else if (opaque) expected = GFX_BLUE;
      }
      assert(c.readPixel(x, y) == expected);
    }
  }
}

void viewportAndLimits() {
  GFX_Sprite c(nullptr);
  assert(c.createSprite(9, 7));
  c.setViewport(-2, 1, 8, 4);
  assert(c.getViewportDatum() && c.getOriginX() == -2 && c.width() == 8);
  int32_t x = INT32_MIN, y = INT32_MIN, right = INT32_MAX, bottom = INT32_MAX;
  assert(c.clipWindow(&x, &y, &right, &bottom));
  assert(x == 0 && y == 1 && right == 5 && bottom == 4);
  c.setOrigin(1, 2);
  c.frameViewport(ink, -1);
  assert(c.getOriginX() == 1 && c.getOriginY() == 2 && c.getViewportDatum());
  c.fillRect(-2, 0, 8, 1, ink);
  c.resetViewport();
  expect(c, {"#######..", "......#..", "#######..", "......#..", "......#..", "#######..", "........."});

  c.setViewport(INT32_MAX, INT32_MAX, 16, 16, false);
  assert(!c.checkViewport(0, 0, 1, 1));
  c.fillCircle(2, 3, 30, ink);
  c.resetViewport();
  c.drawLine(INT32_MIN, INT32_MIN, INT32_MAX, INT32_MAX, ink);
  expect(c, {"#........", ".#.......", "..#......", "...#.....", "....#....", ".....#...", "......#.."});
  c.drawCircle(INT32_MAX, 0, INT32_MAX, ink);
  expect(c, {"#........", "#........", "#........", "#........", "#........", "#........", "#........"});
  c.fillTriangle(INT32_MIN, 0, INT32_MAX, 0, 0, INT32_MAX, ink);
  expect(c, {"#########", "#########", "#########", "#########", "#########", "#########", "#########"});
}

// Use concrete sink types so TileCanvas exercises its own clipped triangle
// and rounded-rectangle paths even after the logical viewport is enlarged.
template<class Surface>
void paint(Surface &c, int radius) {
  c.setViewport(2, 1, 31, 22, true);
  c.fillRoundRect(-1, -1, 32, 24, radius, ink);
  c.drawRoundRect(2, 0, 27, 22, radius, GFX_GREEN);
  c.fillTriangle(7, -5, 29, 26, -6, 19, GFX_BLUE);
  c.setOrigin(5, 4);
  c.drawCircle(13, 10, radius, GFX_RED);
  c.fillCircle(21, 15, radius, GFX_ORANGE);
  c.drawEllipse(14, 12, 16, 8, GFX_NAVY);
  c.fillEllipse(-1, 1, 7, 11, GFX_CYAN);
  c.drawBitmap(0, 3, bitmap, 13, 4, GFX_WHITE);
  c.drawXBitmap(15, 11, bitmap, 13, 4, GFX_YELLOW, GFX_PURPLE);
  c.resetViewport();
}

void tiledRendering() {
  using namespace nice_gfx;
  constexpr int w = 35, h = 25, stride = 13, rows = 7;
  GFX_Sprite whole(nullptr);
  assert(whole.createSprite(w, h));
  TileCanvas tile(w, h);
  for (int radius = 0; radius <= 12; ++radius) {
    whole.fillScreen(paper);
    paint(whole, radius);
    for (auto order : {PixelOrder::Native, PixelOrder::Wire}) {
      for (int y = 0; y < h; y += rows) for (int x = 0; x < w; x += 11) {
        const DirtyRect area(x, y, std::min(11, w - x), std::min(rows, h - y));
        std::array<uint16_t, stride * rows + 2> memory;
        memory.fill(paper);
        assert(tile.attach(area, memory.data()+1, memory.size()-2, stride, order) == Status::Ok);
        paint(tile, radius);
        for (int j = 0; j < rows; ++j) for (int i = 0; i < stride; ++i) {
          if (i < area.width && j < area.height)
            assert(tile.readPixel(x+i, y+j) == whole.readPixel(x+i, y+j));
          else assert(memory[1 + j*stride + i] == paper);
        }
        assert(memory.front() == paper && memory.back() == paper);
        tile.detach();
      }
    }
  }
}
}  // namespace

int main() {
  silhouettes();
  packedBitmaps();
  viewportAndLimits();
  tiledRendering();
  std::puts("Shape, viewport and tile tests passed");
}
