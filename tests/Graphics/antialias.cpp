#ifdef NDEBUG
#undef NDEBUG
#endif
#include "Graphics/Sprite.h"
#include "Graphics/TileCanvas.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace {
constexpr int size = 51;
constexpr int mid = size / 2;

void checkArcs() {
  GFX_Sprite image(nullptr);
  assert(image.createSprite(size, size));
  for (int from : {0, 20, 45, 90, 135, 180, 210, 270, 315, 350, 360}) {
    for (int to : {0, 20, 45, 90, 135, 180, 210, 270, 315, 350, 360}) {
      for (bool smooth : {false, true}) {
        image.fillSprite(0);
        image.drawArc(mid, mid, 21, 12, from, to, GFX_WHITE, 0, smooth);
        for (int y = -mid; y <= mid; ++y) for (int x = -mid; x <= mid; ++x) {
          const double r = std::sqrt(x*x + y*y);
          double angle = std::atan2(double(-x), double(y)) * 180.0 / std::acos(-1.0);
          if (angle < 0) angle += 360;
          const int sweep = to < from ? to + 360 - from : to - from;
          double step = angle - from;
          if (step < -0.000001) step += 360;
          const auto color = image.readPixel(x+mid, y+mid);
          const bool inside = sweep > 0 && step <= sweep + 0.000001;
          if (inside && r >= 12 && r <= 21 && color != GFX_WHITE) {
            std::fprintf(stderr, "arc %d..%d, smooth=%d at (%d,%d) r=%lf angle=%lf color=%04x\n",
                         from,to,int(smooth),x,y,r,angle,color);
            assert(false);
          }
          if (!inside || (smooth ? r <= 11 || r >= 22 : r < 12 || r > 21)) assert(color == 0);
        }
      }
    }
  }
  image.fillSprite(0);
  image.drawSmoothArc(mid, mid, 18, 12, 0, 90, GFX_RED, 0, true);
  assert(image.readPixel(mid+2, mid+15) == GFX_RED);
  assert(image.readPixel(mid+6, mid+15) == 0);
  assert(image.readPixel(mid-15, mid-2) == GFX_RED);
  // Diagonals pass through exact pixel centers. Exercise large logical
  // coordinates without allocating a full-size framebuffer.
  for (int angle : {45, 135, 225, 315}) {
    const int dx = angle < 180 ? -4000 : 4000;
    const int dy = angle == 45 || angle == 315 ? 4000 : -4000;
    for (int start : {angle, angle-30}) {
      image.fillSprite(0);
      image.drawArc(mid-dx, mid-dy, 5700, 5600, start, start+30, GFX_RED, 0);
      assert(image.readPixel(mid, mid) == GFX_RED);
      assert((image.readPixel(mid-1, mid) == GFX_RED) != (image.readPixel(mid+1, mid) == GFX_RED));
    }
  }
}

void drawScene(NICE_GFX &gfx) {
  gfx.fillSmoothRoundRect(3, 2, 38, 35, 12, GFX_GREEN);
  gfx.drawSmoothRoundRect(2, 3, 5, 3, 42, 37, GFX_BLUE, 0x00FFFFFF, 7);
  gfx.fillSmoothCircle(25, 24, 20, GFX_RED, GFX_BLACK);
  gfx.drawSmoothCircle(17, 18, 10, GFX_WHITE, 0x00FFFFFF);
  gfx.drawArc(29, 20, 18, 9, 309, 183, GFX_GREEN, 0x00FFFFFF);
  gfx.drawSmoothArc(25, 25, 24, 18, 315, 125, GFX_CYAN, 0, true);
  gfx.drawWedgeLine(30.25f, 7.5f, 11.0f, 48.0f, 2, 4, GFX_PINK);
  gfx.drawWideLine(-3, 32, 39, 21, 3, GFX_WHITE);
  gfx.drawSpot(10.25f, 16.75f, 4, GFX_GOLD);
}

void checkTiling() {
  GFX_Sprite full(nullptr), translated(nullptr);
  assert(full.createSprite(size, size) && translated.createSprite(size+10, size+10));
  drawScene(full);
  translated.setViewport(6, 4, size, size);
  drawScene(translated);
  translated.resetViewport();
  nice_gfx::TileCanvas tile(size, size);
  for (int y=0; y<size; y+=3) for (int x=0; x<size; x+=3) {
    uint16_t pixels[9] = {};
    assert(tile.attach({x,y,3,3},pixels,9,3,nice_gfx::PixelOrder::Native) == nice_gfx::Status::Ok);
    drawScene(tile);
    for (int n=0; n<9; ++n) {
      const int px=x+n%3, py=y+n/3;
      assert(pixels[n] == full.readPixel(px,py));
      assert(pixels[n] == translated.readPixel(px+6,py+4));
    }
  }
}

void extremes() {
  GFX_Sprite s(nullptr);
  assert(s.createSprite(20,20));
  s.drawArc(INT32_MIN,INT32_MAX,INT32_MAX,1,30,315,0xffff,0);
  s.drawSmoothArc(INT32_MAX,10,INT32_MAX,0,310,122,0xffff,0,true);
  s.drawSmoothCircle(0,10,INT32_MAX,0x1234,0);
  s.drawWideLine(0,0,0,0,2,0xf800,0);
  assert(s.readPixel(0,0) == GFX_RED);
  s.drawWedgeLine(NAN,0,0,0,1,2,0x1234,0);
  s.drawWedgeLine(0,0,INFINITY,1,1,2,0x1234,0);
  s.setOrigin(INT32_MIN,INT32_MIN);
  s.drawArc(INT32_MAX,INT32_MAX,2,0,0,180,0xffff,0);
}
}

int main() {
  checkArcs();
  checkTiling();
  extremes();
  std::puts("Arc, coverage and tile tests passed");
}
