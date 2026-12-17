#pragma once
#include <initializer_list>

// Each callback receives the full host run length. The MCU harness scales it
// down to keep each measurement shorter than the task watchdog interval.
template<class Bench>
int paintScenes(Bench bench) {
  GFX_Sprite canvas(nullptr);
  if (!canvas.createSprite(320, 240)) return 1;
  static uint8_t pattern[32 * 64];
  for (unsigned i = 0; i < sizeof(pattern); ++i) pattern[i] = i % 7 ? 255 : 0;
  bench("fill", 15000, [&](int i) { canvas.fillSprite(i); });
  bench("bitmap", 5000, [&](int i) { canvas.drawBitmap(8, 8, pattern, 256, 64, i); });
  bench("triangle", 6000, [&](int i) { canvas.fillTriangle(5, 20, 300, 18, 50, 220, i); });
  bench("circle", 6000, [&](int i) { canvas.fillCircle(160, 120, 105, i); });
  bench("smoothCircle", 4000, [&](int i) { canvas.fillSmoothCircle(160, 120, 105, i, 0); });
  bench("arc", 4000, [&](int i) { canvas.drawArc(160, 120, 110, 92, 45, 315, i, 0); });
  bench("wideLine", 4000, [&](int i) { canvas.drawWideLine(18, 10, 296, 220, 10, i, 0); });
  bench("roundRect", 6000, [&](int i) { canvas.fillRoundRect(8, 15, 270, 175, 22, i); });
  bench("ellipse", 4000, [&](int i) { canvas.fillEllipse(160, 120, 120, 88, i); });
  bench("text", 5000, [&](int i) { canvas.drawString("NICE_GFX", 25 + (i & 1), 20); });
  canvas.setViewport(100, 35, 32, 16, false);
  bench("partialTriangle", 30000, [&](int i) { canvas.fillTriangle(5, 20, 300, 18, 50, 220, i); });
  bench("partialCircle", 30000, [&](int i) { canvas.fillCircle(160, 120, 105, i); });
  bench("partialArc", 15000, [&](int i) { canvas.drawArc(160, 120, 110, 92, 45, 315, i, 0); });
  canvas.resetViewport();
  for (int bpp : {1, 4, 8, 16}) {
    canvas.setColorDepth(bpp);
    if (!canvas.created()) return 1;
    const char *name = bpp == 1 ? "scroll1" : bpp == 4 ? "scroll4" : bpp == 8 ? "scroll8" : "scroll16";
    bench(name, 1000, [&](int i) { canvas.scroll((i & 1) ? 3 : -3, 1); });
  }
  return 0;
}
