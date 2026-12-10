#pragma once
#include "SizedPanel.h"
#include "../../Drivers/Display/ST7789.h"
#include "../../Drivers/Display/JD9853A.h"
#include "../../Drivers/Display/ST7789P.h"

namespace nice_gfx {

namespace controllers {
// Seeed's XIAO 0.96-inch panel uses its own power and gamma settings.
inline void init_SeeedXiao096(PanelSequence &s) {
  s.writecommand(0x01); // Software reset
  s.delay(150);
  s.writecommand(0x11); // Sleep out
  s.delay(120);
  s.writecommand(0x3A); // RGB565
  s.writedata(0x55);
  s.writecommand(0x36);
  s.writedata(s.colorOrder);
  static const uint8_t setup[] = {
    12,
    0xB0, 2, 0x00, 0xF0, // RAM control
    0xB2, 5, 0x0C, 0x0C, 0x00, 0x33, 0x33, // Porch control
    0xB7, 1, 0x35, // Gate control
    0xBB, 1, 0x19, // VCOM
    0xC0, 1, 0x2C, // LCM control
    0xC2, 1, 0x01, // VDV/VRH enable
    0xC3, 1, 0x12, // VRH
    0xC4, 1, 0x20, // VDV
    0xC6, 1, 0x0F, // Frame rate
    0xD0, 2, 0xA4, 0xA1, // Power control
    0xE0, 14, 0xF0, 0x09, 0x13, 0x12, 0x12, 0x2B, 0x3C, 0x44, 0x4B, 0x1B, 0x18, 0x17, 0x1D, 0x21,
    0xE1, 14, 0xF0, 0x09, 0x13, 0x0C, 0x0D, 0x27, 0x3B, 0x44, 0x4D, 0x0B, 0x17, 0x17, 0x1D, 0x21,
  };
  s.commandList(setup);
  s.writecommand(0x13); // Normal display mode
  s.delay(10);
  s.writecommand(0x29); // Display on
  s.writecommand(0x21); // Panel options apply the final inversion state.
}

inline void rotate_SeeedXiao096(PanelSequence &s, uint8_t rotation) {
  rotate_ST7789(s, rotation);
  s.colstart = (s.rotation & 1) ? 0 : 24;
  s.rowstart = (s.rotation & 1) ? 24 : 0;
}

inline ControllerProfile profile_SeeedXiao096() {
  ControllerProfile profile = profile_ST7789();
  profile.width = 80;
  profile.height = 160;
  profile.softReset = 0; // Already in the panel sequence.
  profile.initialize = init_SeeedXiao096;
  profile.rotate = rotate_SeeedXiao096;
  return profile;
}
} // namespace controllers

class ST7789_80x160 : public Panel {
  static PanelOptions settings(PanelOptions options) {
    if (options.inversion == -1) options.inversion = 0;
    return options;
  }

 public:
  static constexpr bool paddedCommands = ST7789::paddedCommands;
  static constexpr uint8_t spiMode = ST7789::spiMode;
  ST7789_80x160(Transport &bus, int reset = -1, PanelOptions options = PanelOptions())
      : Panel(bus, controllers::profile_SeeedXiao096(), reset, settings(options)) {}
};

// This module has its own initialization sequence and rotation offsets.
using SeeedXiao096Panel = ST7789_80x160;

class ST7789_135x240 : public SizedPanel<ST7789,135,240> {
  static PanelOptions settings(PanelOptions options) {
    if (options.colorOrder == ColorOrder::Default) options.colorOrder = ColorOrder::RGB;
    if (options.inversion == -1) options.inversion = 1;
    return options;
  }

 public:
  ST7789_135x240(Transport &bus, int reset = -1, PanelOptions options = PanelOptions())
      : SizedPanel<ST7789,135,240>(bus, reset, settings(options)) {}
};

using ST7789V2_170x320 = SizedPanel<ST7789,170,320>;
using ST7789V2_240x280 = SizedPanel<ST7789,240,280>;
using ST7789T3_240x320 = SizedPanel<ST7789,240,320>;

} // namespace nice_gfx
