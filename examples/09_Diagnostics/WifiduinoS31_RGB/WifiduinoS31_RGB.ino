#include <NICE_GFX.h>
#include <Drivers/Touch/GT911.h>
#include <Platform/Arduino/TouchWire.h>
#include <driver/gpio.h>
#include <optional>
#include "RenderBenchmark.h"
#include "RotatedImageBenchmark.h"
#include "PresentationBenchmark.h"

using namespace nice_gfx;
VideoScanStats scan;
VideoCopyStats copies;
WifiduinoS31Display lcd(&scan, &copies, WifiduinoS31Display::FastPixelClockHz);
TouchWire touchBus(Wire, -1, -1, true); // LCD already released the shared reset.
std::optional<Gt911> touch;
bool lcdReady = false;
uint32_t reports = 0, touchErrors = 0;

// ST7701 3-line, single-byte status read. Some modules route only SDI.
// Opposite weak biases distinguish an undriven return line from a real reply.
void startLcdCommand(uint8_t command, int inputMode = -1) {
  pinMode(lcd.CommandCs, OUTPUT);
  digitalWrite(lcd.CommandCs, HIGH);
  pinMode(lcd.CommandClock, OUTPUT);
  digitalWrite(lcd.CommandClock, LOW);
  pinMode(lcd.CommandData, OUTPUT);
  digitalWrite(lcd.CommandCs, LOW);
  for (int bit = 8; bit >= 0; --bit) {
    digitalWrite(lcd.CommandData, (command >> bit) & 1); // bit 8 is D/C=0
    delayMicroseconds(3);
    digitalWrite(lcd.CommandClock, HIGH);
    delayMicroseconds(3);
    if (bit == 0 && inputMode >= 0) pinMode(lcd.CommandData, uint8_t(inputMode));
    digitalWrite(lcd.CommandClock, LOW);
  }
}

uint8_t readLcdStatus(uint8_t command, uint8_t inputMode) {
  startLcdCommand(command, inputMode);
  uint8_t value = 0;
  for (int bit = 0; bit < 8; ++bit) {
    delayMicroseconds(3);
    digitalWrite(lcd.CommandClock, HIGH);
    value = uint8_t((value << 1) | digitalRead(lcd.CommandData));
    delayMicroseconds(3);
    digitalWrite(lcd.CommandClock, LOW);
  }
  digitalWrite(lcd.CommandCs, HIGH);
  delayMicroseconds(3);
  pinMode(lcd.CommandData, OUTPUT);
  digitalWrite(lcd.CommandData, LOW);
  return value;
}

void setPanelWhite(bool enabled) {
  // ST7701S Command1 ALLPON / NORON. ALLPON operates independently of RGB data.
  startLcdCommand(enabled ? 0x23 : 0x13);
  digitalWrite(lcd.CommandCs, HIGH);
  delay(60);
  const uint8_t down = readLcdStatus(0x0D, INPUT_PULLDOWN);
  const uint8_t up = readLcdStatus(0x0D, INPUT_PULLUP);
  Serial.printf("PANEL mode-command=%02X RDDIM weak-down=%02X weak-up=%02X\n",
                enabled ? 0x23 : 0x13, down, up);
}

void beginTouch() {
  // V1.2 has 4.7k pull-ups on the carrier. Sample with weak internal
  // pull-downs before Wire enables its own pull-ups.
  pinMode(lcd.TouchSda, INPUT_PULLDOWN);
  pinMode(lcd.TouchScl, INPUT_PULLDOWN);
  delay(2);
  Serial.printf("Carrier I2C with weak pulldowns: SDA=%d SCL=%d\n",
                digitalRead(lcd.TouchSda), digitalRead(lcd.TouchScl));
  pinMode(lcd.TouchSda, INPUT);
  pinMode(lcd.TouchScl, INPUT);
  if (!Wire.begin(lcd.TouchSda, lcd.TouchScl, 100000)) {
    Serial.println("FAIL I2C begin");
    return;
  }
  for (uint8_t address : {0x5D, 0x14}) {
    uint8_t id[4] = {}, size[4] = {};
    const uint8_t productReg[] = {0x81, 0x40}, sizeReg[] = {0x80, 0x48};
    Wire.beginTransmission(address);
    const uint8_t ack = Wire.endTransmission();
    Serial.printf("I2C 0x%02X probe=%u\n", address, ack);
    if (ack != 0) continue;
    const Status result = touchBus.transfer(address, productReg, 2, id, sizeof(id));
    Serial.printf("Product ID read=%u bytes=%02X %02X %02X %02X\n",
                  unsigned(result), id[0], id[1], id[2], id[3]);
    if (result != Status::Ok) continue;
    // The EP28062S sample reports "963" in the Goodix product ID register.
    if (memcmp(id, "911", 3) != 0 && memcmp(id, "963", 4) != 0) continue;
    if (touchBus.transfer(address, sizeReg, 2, size, sizeof(size)) != Status::Ok) continue;
    const uint16_t width = size[0] | uint16_t(size[1]) << 8;
    const uint16_t height = size[2] | uint16_t(size[3]) << 8;
    touch.emplace(touchBus, width, height, address);
    if (touch->begin() == Status::Ok) {
      Serial.printf("Goodix addr=0x%02X id=%.4s range=%ux%u\n", address, (const char *)id, width, height);
      return;
    }
    touch.reset();
  }
  Serial.println("FAIL Goodix touch setup at 0x5D and 0x14");
}

void drawPattern() {
  lcd.startWrite();
  lcd.fillScreen(GFX_BLACK);
  const uint16_t colors[] = {GFX_RED, GFX_GREEN, GFX_BLUE};
  const char *labels[] = {"R", "G", "B"};
  for (int i = 0; i < 3; ++i) {
    lcd.fillRect(i * 160, 0, 160, 240, colors[i]);
    lcd.setTextColor(GFX_WHITE, GFX_BLACK);
    lcd.setTextSize(4);
    lcd.setCursor(i * 160 + 66, 90);
    lcd.print(labels[i]);
  }
  for (int x = 0; x < 32; ++x) {
    uint8_t gray = x * 255 / 31;
    lcd.fillRect(15 * x, 246, 15, 54, lcd.color565(gray, gray, gray));
  }
  lcd.setTextSize(2);
  lcd.setCursor(20, 330);
  lcd.print("Wifiduino S31   480 x 640");
  lcd.drawRect(0, 0, 480, 640, GFX_WHITE);
  lcd.endWrite();
  const Status draw = lcd.present();
  // Give the RGB peripheral two scan periods to latch the published buffer.
  delay(60);
  const PixelView frame = nice_gfx::detail::DisplayAccess::panel(lcd)->presentedPixels();
  bool match = draw == Status::Ok && frame.valid() && frame.order == PixelOrder::Native &&
               frame.width == 480 && frame.height == 640;
  if (match) {
    const auto *pixels = reinterpret_cast<const uint16_t *>(frame.data);
    for (int i = 0; i < 3; ++i)
      match = match && pixels[40 * frame.stride + i * 160 + 80] == colors[i];
    match = match && pixels[639 * frame.stride + 479] == GFX_WHITE &&
            pixels[638 * frame.stride + 478] == GFX_BLACK;
  }
  Serial.printf("PATTERN draw=%u framebuffer=%s\n", unsigned(draw), match ? "PASS" : "FAIL");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("EP28062S ESP32-S31 psram=%u\n", ESP.getPsramSize());
  Status status = lcd.beginChecked();
  lcdReady = status == Status::Ok;
  Serial.printf("LCD begin=%u size=%dx%d\n", unsigned(status), lcd.width(), lcd.height());
  if (lcdReady) drawPattern();
  gpio_input_enable(gpio_num_t(lcd.SharedReset));
  gpio_input_enable(gpio_num_t(lcd.Backlight));
  Serial.printf("MCU pins: LCD_RST=%d BL=%d\n",
                gpio_get_level(gpio_num_t(lcd.SharedReset)), gpio_get_level(gpio_num_t(lcd.Backlight)));
  if (lcdReady) {
    for (uint8_t reg : {0x0A, 0x0B, 0x0C}) {
      const uint8_t down = readLcdStatus(reg, INPUT_PULLDOWN);
      const uint8_t up = readLcdStatus(reg, INPUT_PULLUP);
      Serial.printf("ST7701 reg=%02X weak-down=%02X weak-up=%02X\n", reg, down, up);
    }
  }
  Serial.println("Serial: a=panel white, w=RGB white, p=RGB pattern, b=backlight, t=optional touch, r=render benchmark, l=landscape image benchmark");
  Serial.println("f=900 frames/orientation, F=3600; 6=60 Hz, 7=75 Hz, 8=30 MHz PCLK");
}

void loop() {
  if (Serial.available()) {
    const int key = Serial.read();
    if (lcdReady && (key == '6' || key == '7' || key == '8')) {
      const uint32_t hz = key == '6' ? lcd.DefaultPixelClockHz : key == '7' ? 572u*672u*75u : lcd.FastPixelClockHz;
      const auto clockStatus = lcd.setPixelClockHz(hz);
      Serial.printf("CLOCK requested_hz=%lu status=%u\n", (unsigned long)hz, unsigned(clockStatus));
    }
    if (lcdReady && (key == 'f' || key == 'F')) {
      Serial.printf("FPS verify=%s\n", presentation_test::run(lcd, scan, copies, key == 'F' ? 3600 : 900) ? "PASS" : "FAIL");
      drawPattern();
    }
    if (lcdReady && key == 'l') {
      Serial.printf("ROTATE verify=%s\n", rotated_image_test::benchmark(lcd, copies) ? "PASS" : "FAIL");
      drawPattern();
    }
    if (key == 't' && !touch) beginTouch();
    if (lcdReady && key == 'r') {
      benchmarkRgb(lcd, copies);
      Serial.printf("VERIFY retention=%s\n", verifyRgbRetention(lcd) ? "PASS" : "FAIL");
      drawPattern();
    }
    if (lcdReady && key == 'a') setPanelWhite(true);
    if (lcdReady && key == 'w') {
      setPanelWhite(false);
      lcd.fillScreen(GFX_WHITE);
      Serial.printf("WHITE draw=%u\n", unsigned(lcd.present()));
    }
    if (lcdReady && key == 'p') {
      setPanelWhite(false);
      drawPattern();
    }
    if (lcdReady && key == 'b') {
      for (bool on : {false, true}) {
        const Status result = lcd.setBacklight(on);
        gpio_input_enable(gpio_num_t(lcd.Backlight));
        delay(10);
        Serial.printf("BL request=%u status=%u MCU pin=%d\n", on, unsigned(result),
                      gpio_get_level(gpio_num_t(lcd.Backlight)));
        if (!on) delay(800);
      }
    }
  }
  if (touch) {
    Gt911::Frame frame{};
    touch->getTouchFrame(frame, 480, 640);
    if (touch->status() != Status::Ok) ++touchErrors;
    else if (frame.ready) {
      if (frame.count) {
        ++reports;
        const auto &p = frame.contacts[0];
        if (lcdReady) lcd.fillCircle(p.x, p.y, 4, GFX_YELLOW);
        if (reports <= 4 || reports % 15 == 0)
          Serial.printf("TOUCH x=%u y=%u contacts=%u\n", p.x, p.y, frame.count);
      } else Serial.println("RELEASE");
    }
  }
  static uint32_t lastPrint = 0;
  if (millis() - lastPrint >= 3000) {
    Serial.printf("SCAN frames=%lu period_us=%lu", (unsigned long)scan.frames(), (unsigned long)scan.periodMicros());
    if (touch) Serial.printf(" touch_reports=%lu touch_errors=%lu", (unsigned long)reports, (unsigned long)touchErrors);
    Serial.println();
    lastPrint = millis();
  }
  delay(8);
}
