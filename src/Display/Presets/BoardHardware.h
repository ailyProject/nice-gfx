#pragma once
#include "../VideoDisplay.h"
#include "PanelProfiles/ST7701_JC4880.h"
#include "PanelProfiles/JD9165_JC1060.h"
#if defined(CONFIG_IDF_TARGET_ESP32S3) && SOC_LCD_RGB_SUPPORTED
#include "../../Core/I2c.h"
#include "../../Drivers/Display/Video/ST7701_RGB.h"
namespace nice_gfx { namespace detail {
inline void configureWaveshare4B(RgbConfig &c, VideoWrite write, void *context) {
  c.rgb.bounce_buffer_size_px = 480 * 20;
  c.frameAtomic = true;
  c.interruptCore = 0;
  c.commandWrite = write;
  c.commandContext = context;
  c.init = VideoInitOverride(video::ST7701_RGB_Type1_Init, sizeof(video::ST7701_RGB_Type1_Init) / sizeof(VideoInitCommand));
}
} }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) && SOC_LCD_RGB_SUPPORTED
namespace nice_gfx { namespace detail {
struct RgbDiagnosticsStorage {
  VideoCopyStats copyStats_;
  VideoScanStats scanStats_;
};
} }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4) && SOC_MIPI_DSI_SUPPORTED
#include "../../Drivers/Touch/GT911.h"
#include "../../Platform/ESP32/Bus/BoardI2c.h"
namespace nice_gfx { namespace detail {
inline void configureP4xScanout(MipiConfig &c) {
  c.frameAtomic = MipiConfig::supportsFrameAtomic();
  c.dpi.num_fbs = MipiConfig::supportsPipelinedFramebuffers() ? 3 : (c.frameAtomic ? 2 : 1);
}
class BoardGt911 : public Gt911 {
 public:
  BoardGt911(I2cBus &bus, uint16_t width, uint16_t height, uint8_t address, const uint16_t *calibration)
      : Gt911(bus, width, height, address), preferredAddress_(address) {
    setCalibration(calibration);
  }
  I2cBus &i2cBus() { return bus_; }
  Status begin() override {
    // Without reset/interrupt GPIOs, the board sets the GT911 address.
    const uint8_t addresses[] = {preferredAddress_, uint8_t(preferredAddress_ == 0x5D ? 0x14 : 0x5D)};
    for (uint8_t address : addresses) {
      address_ = address;
      uint8_t product[3];
      if (Gt911::begin() == Status::Ok && reg16(0x8140, product, sizeof(product)) &&
          product[0] == '9' && product[1] == '1' && product[2] == '1')
        return Status::Ok;
    }
    ready_ = false;
    return status_ = Status::IoError;
  }
 private:
  uint8_t preferredAddress_;
};
} } // namespace nice_gfx::detail
#endif
