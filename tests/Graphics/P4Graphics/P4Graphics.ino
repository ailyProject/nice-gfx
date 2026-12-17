// Offscreen ESP32-P4 benchmark. No display pins or external peripherals required.
#include <NICE_GFX.h>
#include "Bench.h"
#include <esp_timer.h>
#include <esp_heap_caps.h>

struct P4Bench {
  template<class F> void operator()(const char *name, int count, F paint) const {
    count = count / 40 + 10;
    for (int i = 0; i < 8; ++i) paint(i);
    const int64_t start = esp_timer_get_time();
    for (int i = 0; i < count; ++i) paint(i);
    const int64_t us = esp_timer_get_time() - start;
    Serial.printf("%s %lld\n", name, (us * 1000 + count / 2) / count);
    delay(2);
  }
};

static bool checkPixels() {
  GFX_Sprite s(nullptr);
  for (int depth : {1, 4, 8, 16}) {
    s.setColorDepth(depth);
    if (!s.createSprite(33, 19, 2)) return false;
    s.fillSprite(0);
    s.setViewport(3, 4, 13, 10);
    s.fillTriangle(0, 0, 12, 0, 6, 9, GFX_WHITE);
    s.resetViewport();
    if (!s.readPixelValue(9, 9) || s.readPixelValue(2, 4)) return false;
    s.frameBuffer(2);
    s.fillSprite(0);
    s.fillCircle(16, 10, 7, GFX_WHITE);
    if (!s.readPixelValue(16, 10) || s.readPixelValue(24, 10)) return false;
    s.deleteSprite();
  }
  return heap_caps_check_integrity_all(false);
}

void setup() {
  Serial.begin(115200);
  delay(1300);
}

void loop() {
  Serial.printf("P4 BEGIN %u MHz, PSRAM %u, ns/op\n", getCpuFrequencyMhz(), ESP.getPsramSize());
  const bool ok = checkPixels();
  const int result = paintScenes(P4Bench{});
  Serial.printf("P4 END pixels=%s benchmark=%d heap=%s\n", ok ? "PASS" : "FAIL", result,
                heap_caps_check_integrity_all(false) ? "PASS" : "FAIL");
  delay(700);
}
