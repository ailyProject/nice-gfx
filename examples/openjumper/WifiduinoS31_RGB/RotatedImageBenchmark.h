#pragma once
#include <Display/AdaptiveVideoDisplay.h>
#include <esp_heap_caps.h>
#include <memory>
#include <new>

namespace rotated_image_test {
using namespace nice_gfx;
using Display = AdaptiveVideoDisplay<480, 640>;
constexpr size_t Pixels = 480u * 640;

// Check scanout coordinates independently of the renderer. 'left' skips the
// clipped column of a wider source. RGB565 wire words have reversed bytes.
inline bool check(WifiduinoS31Display &board, const uint16_t *image, size_t stride,
                  unsigned direction, size_t left = 0, bool wire = false, bool overlay = false) {
  delay(60);
  const auto frame = frameBackend(board)->presentedPixels();
  if (!frame.valid() || frame.order != PixelOrder::Native || frame.width != 480 || frame.height != 640) return false;
  const auto *scanout = reinterpret_cast<const uint16_t *>(frame.data);
  for (unsigned y = 0; y < 640; ++y) {
    for (unsigned x = 0; x < 480; ++x) {
      const unsigned lx = direction ? y : x, ly = direction ? 479 - x : y;
      uint16_t expected = image[ly * stride + lx + left];
      if (wire) expected = uint16_t(expected >> 8 | expected << 8);
      if (overlay && lx == 17 && ly == 23) expected = GFX_YELLOW;
      if (scanout[y * frame.stride + x] != expected) {
        Serial.printf("ROTATE mismatch x=%u y=%u\n", x, y);
        return false;
      }
    }
  }
  return true;
}

inline bool benchmark(WifiduinoS31Display &board, const VideoCopyStats &copies) {
  auto &physical = *frameBackend(board);
  std::unique_ptr<Display::Portrait> rotated(new (std::nothrow) Display::Portrait(physical));
  std::unique_ptr<uint16_t, decltype(&heap_caps_free)> storage(static_cast<uint16_t *>(
      heap_caps_aligned_alloc(64, 2 * Pixels * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)),
      heap_caps_free);
  if (!rotated || !storage) return false;
  Display gfx(physical, *rotated);
  uint16_t *const images[] = {storage.get(), storage.get() + Pixels};
  for (size_t i = 0; i < Pixels; ++i) {
    images[0][i] = uint16_t(i * 251 + 0x415);
    images[1][i] = uint16_t(~images[0][i]);
  }
  constexpr unsigned warmup = 4, samples = 32;
  struct Case { unsigned direction; bool wire; };
  const Case cases[] = {{0, false}, {1, false}, {0, true}, {1, true}};
  for (const auto &test : cases) {
    const unsigned direction = test.direction;
    if (gfx.selectOrientation(direction) != Status::Ok) return false;
    gfx.setSwapBytes(!test.wire);
    uint32_t means[2] = {};
    const uint32_t rotations = rotated->rotatedRegions();
    for (unsigned continuous = 0; continuous <= 1; ++continuous) {
      uint32_t sum = 0;
      for (unsigned i = 0; i < warmup + samples; ++i) {
        auto *image = images[i % 2];
        image[0] = uint16_t(i + continuous * (warmup + samples));
        if (!continuous) delay(52); // More than two scan periods.
        const auto start = micros();
        gfx.startWrite();
        gfx.pushImage(0, 0, gfx.width(), gfx.height(), image);
        gfx.endWrite();
        if (gfx.lastError() != Status::Ok || gfx.present() != Status::Ok) return false;
        if (i >= warmup) sum += micros() - start;
      }
      means[continuous] = sum / samples;
    }
    if (!check(board, images[(warmup + samples - 1) % 2], gfx.width(), direction, 0, test.wire)) return false;
    Serial.printf("ROTATE %u %s n=%u isolated_us=%lu stream_us=%lu hardware_rotations=%lu\n",
                  direction * 90, test.wire ? "wire" : "native", samples, (unsigned long)means[0], (unsigned long)means[1],
                  (unsigned long)(rotated->rotatedRegions() - rotations));
  }
  // A packed image may start a single word into a larger allocation.
  gfx.setSwapBytes(true);
  gfx.pushImage(0, 0, gfx.width(), gfx.height(), storage.get() + 1);
  if (gfx.lastError() != Status::Ok || gfx.present() != Status::Ok ||
      !check(board, storage.get() + 1, gfx.width(), 1)) return false;
  // One write batch: discard the first mark, upload a cropped wire image,
  // then preserve the second mark. Exactly one RGB frame may be submitted.
  const auto commits = copies.frameCommits;
  const size_t stride = gfx.width() + 1;
  gfx.setSwapBytes(false);
  gfx.startWrite();
  gfx.drawPixel(3, 4, GFX_RED);
  gfx.pushImage(-1, 0, stride, gfx.height(), storage.get());
  gfx.drawPixel(17, 23, GFX_YELLOW);
  gfx.endWrite();
  return gfx.lastError() == Status::Ok && gfx.present() == Status::Ok && copies.frameCommits == commits + 1 &&
         check(board, storage.get(), stride, 1, 1, true, true);
}
}
