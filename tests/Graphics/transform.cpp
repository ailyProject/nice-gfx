// Compare optimized in-place moves and clipped rotation with a per-pixel reference.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "Graphics/Sprite.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace {
uint32_t state = 9;
int pick(unsigned limit) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return int(state % limit);
}

void checkMoves(int depth) {
  GFX_Sprite src(nullptr), dst(nullptr);
  src.setColorDepth(depth);
  dst.setColorDepth(depth);
  assert(src.createSprite(63, 35) && dst.createSprite(63, 35));
  for (int trial = 0; trial < 1500; ++trial) {
    src.setRotation(depth == 1 ? pick(4) : 0);
    const int w = src.width(), h = src.height();
    // Exercise both the single whole-buffer move and the per-row copy.
    const int left = trial % 3 ? pick(w) : 0, top = pick(h);
    const int width = trial % 3 ? 1 + pick(w - left) : w, height = 1 + pick(h - top);
    const int dx = pick(2 * width + 1) - width, dy = pick(2 * height + 1) - height;
    uint16_t original[63][63];
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
      src.drawPixel(x, y, pick(depth == 1 ? 2 : 65536));
      original[y][x] = src.readPixelValue(x, y);
    }
    const auto inside = [&](int x, int y) {
      return x >= left && x < left + width && y >= top && y < top + height;
    };
    src.setScrollRect(left, top, width, height, 0);
    src.scroll(dx, dy);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
      uint16_t expected = original[y][x];
      if (inside(x, y)) expected = inside(x - dx, y - dy) ? original[y - dy][x - dx] : 0;
      assert(src.readPixelValue(x, y) == expected);
    }
    src.setRotation(0);
    dst.fillSprite(0);
    assert(src.pushToSprite(&dst, dx, dy));
    for (int y = 0; y < dst.height(); ++y) for (int x = 0; x < dst.width(); ++x) {
      const int sx = x - dx, sy = y - dy;
      const bool valid = sx >= 0 && sx < src.width() && sy >= 0 && sy < src.height();
      assert(dst.readPixelValue(x, y) == (valid ? src.readPixelValue(sx, sy) : 0));
    }
  }
}

void checkRotation() {
  GFX_Sprite src(nullptr), dst(nullptr);
  assert(src.createSprite(41, 15) && dst.createSprite(113, 113));
  for (int y = 0; y < 15; ++y)
    for (int x = 0; x < 41; ++x) src.drawPixel(x, y, y * 41 + x + 1);
  for (int trial = 0; trial < 1500; ++trial) {
    const int angle = pick(1441) - 720;
    const int px = pick(120) - 60, py = pick(120) - 60;
    const int tx = pick(160) - 25, ty = pick(160) - 25;
    dst.fillSprite(0);
    src.setPivot(px, py);
    dst.setPivot(tx, ty);
    src.pushRotated(&dst, angle);
    // Quantize the axes once to the API's Q16 grid. Check every cell,
    // including those excluded by the optimized bounding box and spans.
    const float rad = (angle % 360) * (3.14159265358979323846f / 180.0f);
    const double c = std::round(std::cos(rad) * 65536.f) / 65536.;
    const double s = std::round(std::sin(rad) * 65536.f) / 65536.;
    for (int y = 0; y < 113; ++y) for (int x = 0; x < 113; ++x) {
      const int ix = int(std::floor(px + 0.5 + (x - tx) * c + (y - ty) * s));
      const int iy = int(std::floor(py + 0.5 - (x - tx) * s + (y - ty) * c));
      const int expected = ix >= 0 && iy >= 0 && ix < 41 && iy < 15 ? iy * 41 + ix + 1 : 0;
      assert(dst.readPixelValue(x, y) == expected);
    }
  }
}
}

int main() {
  for (int depth : {1, 4, 8, 16}) checkMoves(depth);
  checkRotation();
  std::puts("6000 scroll and blit cases plus 1500 rotations passed");
}
