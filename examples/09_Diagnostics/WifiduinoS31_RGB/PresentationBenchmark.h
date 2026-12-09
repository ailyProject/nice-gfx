#pragma once
#include "RotatedImageBenchmark.h"

namespace presentation_test {
using namespace nice_gfx;

inline bool waitForSwitch(const VideoCopyStats &copies, uint32_t sequence) {
  const uint32_t start = millis();
  while (copies.presentationSequence() != sequence) {
    if (millis() - start >= 250) return false;
    delay(1);
  }
  return true;
}

// Count new RGB DMA links. The independent VSYNC period also lets us
// detect an image that stayed on scanout for more than one refresh.
inline bool run(WifiduinoS31Display &board, const VideoScanStats &scan,
                const VideoCopyStats &copies, unsigned samples = 900) {
  using Display = rotated_image_test::Display;
  if (copies.framebufferCount != 3) {
    Serial.println("FPS requires triple-buffer DMA presentation timestamps");
    return false;
  }
  auto &physical = *frameBackend(board);
  std::unique_ptr<Display::Portrait> rotated(new (std::nothrow) Display::Portrait(physical));
  std::unique_ptr<uint16_t, decltype(&heap_caps_free)> storage(static_cast<uint16_t *>(
      heap_caps_aligned_alloc(64, rotated_image_test::Pixels * sizeof(uint16_t),
                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)), heap_caps_free);
  if (!rotated || !storage) return false;
  Display gfx(physical, *rotated);
  auto *image = storage.get();
  gfx.setSwapBytes(true);
  bool passed = true;
  for (unsigned direction = 0; direction < 2; ++direction) {
    if (gfx.selectOrientation(direction) != Status::Ok) return false;
    const unsigned w = gfx.width(), h = gfx.height();
    for (unsigned y = 0; y < h; ++y)
      for (unsigned x = 0; x < w; ++x)
        image[y*w+x] = uint16_t((x*31/w)<<11 | (y*63/h)<<5 | 12);
    const auto draw = [&](unsigned id) {
      // Each image has a unique frame ID and a moving marker. The source
      // remains at the same address, so pointer identity cannot skip uploads.
      const unsigned previous = (id ? id-1 : 0) % (w-10), next = id % (w-10);
      for (unsigned row = h/2; row < h/2+24; ++row) {
        auto *line = image + row*w;
        line[previous] = uint16_t((previous*31/w)<<11 | (row*63/h)<<5 | 12);
        std::fill_n(line+next, 10, uint16_t(GFX_WHITE));
        if (next == 0 && id) for (unsigned x=w-10; x<w; ++x)
          line[x] = uint16_t((x*31/w)<<11 | (row*63/h)<<5 | 12);
      }
      image[0] = uint16_t(id);
      gfx.pushImage(0, 0, w, h, image);
      return gfx.lastError() == Status::Ok && gfx.present() == Status::Ok;
    };
    delay(60);
    const uint32_t anchor = copies.presentationSequence() + 1;
    if (!draw(0) || !waitForSwitch(copies, anchor)) return false;
    uint32_t first = 0;
    if (!copies.presentationTimestamp(anchor, first)) return false;
    const uint32_t scanUs = scan.periodMicros();
    if (!scanUs) return false;
    uint32_t seen = anchor, last = first, worst = 0, repeated = 0;
    const uint32_t commits = copies.frameCommits, timeouts = copies.linkTimeouts;
    const auto collect = [&]() {
      const uint32_t published = copies.presentationSequence();
      while (seen != published) {
        uint32_t stamp;
        if (!copies.presentationTimestamp(++seen, stamp)) return false;
        const uint32_t gap = stamp-last;
        worst = std::max(worst, gap);
        const uint32_t scans = (gap + scanUs/2) / scanUs;
        if (scans > 1) repeated += scans-1;
        last = stamp;
      }
      return true;
    };
    for (unsigned i = 1; i <= samples; ++i)
      if (!draw(i) || !collect()) return false;
    if (!waitForSwitch(copies, anchor+samples) || !collect()) return false;
    const uint32_t elapsed = last-first;
    const bool exact = rotated_image_test::check(board, image, w, direction);
    const float fps = elapsed ? 1.0e6f * samples / elapsed : 0;
    Serial.printf("FPS angle=%u submitted=%lu switches=%lu elapsed_us=%lu fps=%.2f scan_us=%lu longest_us=%lu repeated=%lu timeouts=%lu pixels=%s\n",
                  direction*90, (unsigned long)(copies.frameCommits-commits), (unsigned long)(seen-anchor),
                  (unsigned long)elapsed, fps, (unsigned long)scanUs, (unsigned long)worst,
                  (unsigned long)repeated, (unsigned long)(copies.linkTimeouts-timeouts), exact ? "PASS" : "FAIL");
    passed = passed && exact && fps>55 && seen-anchor==samples && copies.frameCommits-commits==samples &&
             copies.linkTimeouts==timeouts;
  }
  return passed;
}
}
