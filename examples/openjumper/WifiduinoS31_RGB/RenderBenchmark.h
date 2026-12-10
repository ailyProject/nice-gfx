#pragma once
#include <NICE_GFX.h>

// Compare the whole published frame after reusing the physical buffers. Pixel
// reads occur after the last flip, outside the timed part of the benchmark.
inline bool verifyRgbRetention(nice_gfx::WifiduinoS31Display &gfx) {
  using namespace nice_gfx;
  auto *panel = detail::DisplayAccess::panel(gfx);
  gfx.fillScreen(GFX_BLACK);
  NativeFramebuffer map;
  if (panel->mapNativeFramebuffer(map) != Status::Ok) return false;
  map.pixels[map.stride - 1] = GFX_YELLOW;
  if (panel->finish() != Status::Ok) return false;

  // Exceed the history capacity with separated updates in one frame.
  constexpr unsigned cells = 18;
  gfx.startWrite();
  for (unsigned i = 0; i < cells; ++i)
    gfx.fillRect(24 * i, 200 + 47 * (i % 4), 4, 4, GFX_RED);
  gfx.endWrite();
  const bool oldSwap = gfx.getSwapBytes();
  gfx.setSwapBytes(true);
  uint16_t stamp[] = {GFX_CYAN, GFX_MAGENTA};
  for (unsigned i = 0; i < cells; ++i) {
    const int x = 24 * i, y = 200 + 47 * (i % 4);
    gfx.startWrite();
    gfx.fillRect(x + 1, y + 1, 2, 2, GFX_GREEN);
    gfx.pushImage(x + 8, y, 2, 1, stamp);
    gfx.endWrite();
  }
  gfx.setSwapBytes(oldSwap);
  if (gfx.lastError() != Status::Ok) return false;
  const DirtyRect discard(0, 0, 120, 128);
  if (panel->beginFrame(&discard, 1) != Status::Ok) return false;
  gfx.fillRect(0, 0, 120, 128, GFX_BLUE);
  if (panel->abortFrame() != Status::Ok) return false;
  gfx.drawPixel(0, 0, GFX_WHITE);
  if (gfx.present() != Status::Ok) return false;
  delay(60);
  const PixelView frame = panel->presentedPixels();
  if (!frame.valid() || frame.order != PixelOrder::Native || frame.width != 480 || frame.height != 640) return false;
  const auto *pixels = reinterpret_cast<const uint16_t *>(frame.data);
  for (int y = 0; y < 640; ++y) {
    for (int x = 0; x < 480; ++x) {
      const unsigned cell = unsigned(x) / 24;
      const int dx = x % 24, dy = y - (200 + 47 * int(cell % 4));
      uint16_t wanted = GFX_BLACK;
      if (cell < cells && dy >= 0 && dy < 4 && dx < 4)
        wanted = (dy == 1 || dy == 2) && (dx == 1 || dx == 2) ? GFX_GREEN : GFX_RED;
      if (cell < cells && dy == 0 && (dx == 8 || dx == 9)) wanted = stamp[dx - 8];
      if (y == 0 && x == 0) wanted = GFX_WHITE;
      if (y == 0 && x == 479) wanted = GFX_YELLOW;
      const uint16_t actual = pixels[y * frame.stride + x];
      if (actual != wanted) {
        Serial.printf("VERIFY x=%d y=%d expected=%04x actual=%04x\n", x, y, unsigned(wanted), unsigned(actual));
        return false;
      }
    }
  }
  return true;
}

// One normal graphics transaction per frame. Include buffer acquisition in draw_us
// and the submission fence in total_us. Warm up every case before taking deltas.
inline void benchmarkRgb(nice_gfx::WifiduinoS31Display &gfx, const nice_gfx::VideoCopyStats &copies) {
  constexpr unsigned samples = 32, warmup = 4;
  constexpr unsigned tile = 32;
  static uint16_t image[tile * tile];
  for (unsigned i = 0; i < tile * tile; ++i) image[i] = i % 2 ? GFX_MAGENTA : GFX_CYAN;
  const bool oldSwap = gfx.getSwapBytes();
  gfx.setSwapBytes(true);
  Serial.printf("BENCH buffers=%u ppa_copy=%u ppa_fill=%u\n",
                copies.framebufferCount, copies.ppaReady, copies.ppaFillReady);
  const char *names[] = {"full-fill", "tile-fill", "tile-image", "batched-tiles"};
  for (unsigned test = 0; test < 4; ++test) {
    uint32_t drawUs = 0, totalUs = 0;
    uint64_t inherited = 0;
    for (unsigned i = 0; i < warmup + samples; ++i) {
      if (i == warmup) inherited = copies.inheritedPixels;
      const uint16_t color = (i & 1) ? GFX_GREEN : GFX_RED;
      const uint32_t start = micros();
      gfx.startWrite();
      if (test == 0) gfx.fillScreen(color);
      if (test == 1) gfx.fillRect(16, 16, tile, tile, color);
      if (test == 2) gfx.pushImage(16, 16, tile, tile, image);
      if (test == 3) {
        gfx.fillRect(16, 16, tile, tile, color);
        gfx.pushImage(64, 48, tile, tile, image);
        gfx.drawPixel(111, 93, color);
      }
      const uint32_t drawn = micros();
      const auto status = gfx.lastError();
      gfx.endWrite();
      if (status != nice_gfx::Status::Ok || gfx.present() != nice_gfx::Status::Ok) {
        Serial.printf("BENCH FAIL %s frame=%u\n", names[test], i);
        gfx.setSwapBytes(oldSwap);
        return;
      }
      if (i >= warmup) { drawUs += drawn - start; totalUs += micros() - start; }
    }
    Serial.printf("BENCH %s n=%u draw_us=%lu total_us=%lu inherited_px=%lu\n", names[test], samples,
                  (unsigned long)(drawUs / samples), (unsigned long)(totalUs / samples),
                  (unsigned long)((copies.inheritedPixels - inherited) / samples));
  }
  gfx.setSwapBytes(oldSwap);
}
