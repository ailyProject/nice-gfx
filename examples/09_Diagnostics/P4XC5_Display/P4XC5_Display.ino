// Espressif ESP32-P4X-C5-Function-EV-Board with the supplied 7-inch LCD.
#include <NICE_GFX.h>
#include "FrameRetention.h"

#if !defined(CONFIG_IDF_TARGET_ESP32P4)
#error "Select ESP32P4 Dev Module and enable PSRAM."
#endif

using nice_gfx::Esp32P4XC5FunctionEvBoardDisplay;
using nice_gfx::Status;

nice_gfx::VideoScanStats scan;
nice_gfx::VideoCopyStats copies;
nice_gfx::MipiConfig displayConfig() {
  auto config = Esp32P4XC5FunctionEvBoardDisplay::configuration();
  config.scanStats = &scan;
  config.copyStats = &copies;
  return config;
}
Esp32P4XC5FunctionEvBoardDisplay gfx(displayConfig());
bool displayReady = false;
bool touchReady = false;

bool measureFill(int width, int height) {
  constexpr unsigned samples = 60;
  uint32_t drawUs = 0, totalUs = 0;
  uint64_t priorPixels = 0, priorCopyUs = 0;
  for (unsigned i = 0; i < samples + 4; ++i) {
    if (i == 4) {
      priorPixels = copies.inheritedPixels;
      priorCopyUs = copies.inheritMicros;
    }
    const uint32_t start = micros();
    gfx.startWrite();
    gfx.fillRect(0, 0, width, height, (i & 1) ? GFX_NAVY : GFX_DARKGREY);
    const uint32_t drawn = micros();
    const Status drawStatus = gfx.lastError();
    gfx.endWrite();
    const Status endStatus = gfx.lastError();
    const Status waitStatus = gfx.wait();
    if (drawStatus != Status::Ok || endStatus != Status::Ok || waitStatus != Status::Ok) {
      Serial.printf("FAIL fill %dx%d sample %u draw=%d end=%d wait=%d link_timeouts=%lu\n",
                    width, height, i, int(drawStatus), int(endStatus), int(waitStatus),
                    (unsigned long)copies.linkTimeouts);
      return false;
    }
    if (i >= 4) {
      drawUs += drawn - start;
      totalUs += micros() - start;
    }
  }
  Serial.printf("FILL %dx%d samples=%u draw_us=%.1f draw_and_present_us=%.1f\n",
                width, height, samples, double(drawUs) / samples, double(totalUs) / samples);
  Serial.printf("INHERIT %dx%d pixels_per_update=%.0f us_per_update=%.1f\n", width, height,
                double(copies.inheritedPixels - priorPixels) / samples,
                double(copies.inheritMicros - priorCopyUs) / samples);
  return true;
}

void runDiagnostics() {
  const bool fullOk = measureFill(gfx.width(), gfx.height());
  const bool tileOk = measureFill(64, 64);
  const bool retained = fullOk && tileOk && verifyFrameRetention(gfx);
  Serial.printf("FRAMEBUFFER retention=%s\n", retained ? "PASS" : "FAIL");
  const uint32_t start = micros();
  const uint32_t startFrames = scan.frames();
  delay(1000);
  const uint32_t frames = scan.frames() - startFrames;
  const float scanHz = frames * 1000000.0f / (micros() - start);

  const uint16_t colors[] = {GFX_RED, GFX_GREEN, GFX_BLUE, GFX_CYAN,
                             GFX_MAGENTA, GFX_YELLOW, GFX_WHITE, GFX_BLACK};
  gfx.startWrite();
  gfx.fillScreen(GFX_BLACK);
  for (int i = 0; i < 8; ++i) {
    const int x = gfx.width() * i / 8;
    gfx.fillRect(x, 0, gfx.width() * (i + 1) / 8 - x, gfx.height() * 2 / 3, colors[i]);
  }
  gfx.setFont(nice_gfx::fonts::Fixed6x13);
  gfx.setTextColor(GFX_WHITE, GFX_BLACK);
  gfx.drawString("ESP32-P4X-C5   EK79007   1024 x 600", 16, gfx.height() * 2 / 3 + 16);
  gfx.drawString(touchReady ? "Touch the screen to mark a point." : "GT911 unavailable",
                 16, gfx.height() * 2 / 3 + 40);
  gfx.endWrite();
  const bool barsOk = gfx.lastError() == Status::Ok && gfx.wait() == Status::Ok;
  Serial.printf("SCAN frames=%lu measured_hz=%.2f period_us=%lu\n",
                (unsigned long)frames, scanHz, (unsigned long)scan.periodMicros());
  Serial.printf("DISPLAY %s   Send r to repeat.\n", retained && barsOk && frames ? "PASS" : "FAIL");
}

void setup() {
  Serial.begin(115200);
  // Give a hardware USB CDC monitor a moment to reconnect after reset.
  delay(1500);
  const uint32_t start = micros();
  const Status status = gfx.beginChecked();
  const uint32_t beginUs = micros() - start;
  displayReady = status == Status::Ok;
  Serial.printf("EK79007 init_status=%d init_us=%lu psram_bytes=%lu\n",
                int(status), (unsigned long)beginUs, (unsigned long)ESP.getPsramSize());
  if (!displayReady) return;
  const Status touchStatus = gfx.beginTouch();
  touchReady = touchStatus == Status::Ok;
  Serial.printf("GT911 init_status=%d\n", int(touchStatus));
  runDiagnostics();
}

void loop() {
  if (displayReady && Serial.available() && Serial.read() == 'r') runDiagnostics();
  uint16_t x, y;
  static bool pressed = false;
  const bool touched = touchReady && gfx.getTouch(&x, &y);
  if (touched && !pressed) {
    Serial.printf("TOUCH x=%u y=%u\n", x, y);
    gfx.startWrite();
    gfx.fillCircle(x, y, 7, GFX_BLACK);
    gfx.drawCircle(x, y, 7, GFX_WHITE);
    gfx.endWrite();
  }
  pressed = touched;
  delay(15);
}
