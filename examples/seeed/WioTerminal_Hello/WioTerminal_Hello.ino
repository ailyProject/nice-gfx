#include <NICE_GFX.h>

nice_gfx::WioTerminalDisplay display;

void setup() {
  Serial.begin(115200);
  if (!display.begin()) {
    Serial.println("Display initialization failed");
    return;
  }

  display.fillScreen(GFX_BLACK);
  display.setFont(nice_gfx::fonts::GfxMonoLatin16);
  display.setTextColor(GFX_WHITE, GFX_BLACK);
  display.setTextDatum(MC_DATUM);
  display.drawString("Hello, Wio Terminal!", display.width() / 2, display.height() / 2);
}

void loop() {}
