#include <Arduino.h>
#include <NICE_GFX.h>
#include <Display/Presets/Jc4880ScaledPresentation.h>
#include <algorithm>

#if !NICE_GFX_JC4880_SCALED_PRESENTATION_AVAILABLE
#error "This example needs ESP32-P4 with ESP-IDF 5.5.5 or 6.1.1"
#endif

namespace {
constexpr int SceneWidth = 400;
constexpr int SceneHeight = 240;
constexpr uint32_t FrameUs = 16667;
nice_gfx::Jc4880ScaledPresentation<SceneWidth, SceneHeight> display;
bool ready = false;
uint32_t nextFrame = 0;
unsigned barX = 0;

void drawBox(uint16_t* pixels, int x, int y, int w, int h, uint16_t color) {
  for (int row = y; row < y + h; ++row) {
    std::fill_n(pixels + row * SceneWidth + x, w, color);
  }
}

void drawScene(uint16_t* pixels) {
  drawBox(pixels, 0, 0, SceneWidth, SceneHeight / 2, 0x1929);
  drawBox(pixels, 0, SceneHeight / 2, SceneWidth, SceneHeight / 2, 0x0A0C);
  drawBox(pixels, 0, 0, 16, 16, 0xF800);
  drawBox(pixels, SceneWidth - 16, 0, 16, 16, 0x07E0);
  drawBox(pixels, 0, SceneHeight - 16, 16, 16, 0x001F);
  drawBox(pixels, SceneWidth - 16, SceneHeight - 16, 16, 16, 0xFFE0);
  drawBox(pixels, int(barX), SceneHeight / 2 - 4, 32, 8, 0xFFFF);
}

void checkStatus(nice_gfx::Status status) {
  ready = status == nice_gfx::Status::Ok;
  if (!ready) Serial.printf("JC4880 presenter stopped, status %u.\n", unsigned(status));
}
}  // namespace

void setup() {
  Serial.begin(115200);
  const auto& pins = nice_gfx::Jc4880P443CIWDisplay::preset().pins;
  if (pins.backlight >= 0) {
    pinMode(pins.backlight, OUTPUT);
    digitalWrite(pins.backlight, HIGH);
  }
  checkStatus(display.begin());
  nextFrame = micros();
}

void loop() {
  if (!ready) {
    delay(100);
    return;
  }
  display.poll();
  if (display.status() != nice_gfx::Status::Ok) {
    checkStatus(display.status());
    return;
  }
  const uint32_t now = micros();
  if (int32_t(now - nextFrame) < 0) {
    delay(1);
    return;
  }
  uint16_t* pixels = display.acquire();
  if (!pixels) {
    if (!display.waitForScene(pdMS_TO_TICKS(1))) delay(1);
    return;
  }
  drawScene(pixels);
  checkStatus(display.submit());
  barX = (barX + 2) % (SceneWidth - 32 + 1);
  nextFrame = now + FrameUs;
}
