#pragma once
#include "../VideoDisplay.h"
#include "BoardDefaults.h"

#if defined(CONFIG_IDF_TARGET_ESP32S31) && SOC_LCD_RGB_SUPPORTED
#include "../../Drivers/Display/Video/ST7701_EP28062S.h"

namespace nice_gfx {

// Wifiduino S31, V1.2 carrier and EP28062S 2.8-inch RGB adapter.
class WifiduinoS31Display : public RgbDisplay<VideoController::ST7701, 480, 640> {
  using Base = RgbDisplay<VideoController::ST7701, 480, 640>;
  using Board = BoardPresetTraits<BoardPresetId::WifiduinoS31>;

 public:
  static constexpr bool available = true;
  static constexpr BoardDefaults defaults() { return Board::defaults(); }
  static const BoardPresetInfo &preset() { return Board::info(); }
  static constexpr int TouchSda = Board::defaults().touch.sda, TouchScl = Board::defaults().touch.scl;
  static constexpr int SharedReset = Board::defaults().pins.reset, Backlight = Board::defaults().pins.backlight;
  static constexpr int CommandCs = Board::defaults().pins.cs, CommandClock = Board::defaults().pins.clock,
                       CommandData = Board::defaults().pins.mosi;
  // Keep the EP28062S vendor porches: 572 clocks/line, 672 lines/frame.
  static constexpr uint32_t DefaultPixelClockHz = Board::defaults().frequency;
  static constexpr uint32_t FastPixelClockHz = 30000000;
  explicit WifiduinoS31Display(VideoScanStats *scan = nullptr, VideoCopyStats *copies = nullptr,
                               uint32_t pixelClockHz = DefaultPixelClockHz)
      : Base(configuration(scan, copies, pixelClockHz)) {}

  Status beginChecked() override {
    const bool alreadyReady = backlightReady();
    Status status = setBacklightPin(Backlight);
    if (status == Status::Ok) status = Base::beginChecked();
    if (status == Status::Ok && !alreadyReady) status = setBacklight(true);
    return status;
  }

 private:
  static RgbConfig configuration(VideoScanStats *scan, VideoCopyStats *copies, uint32_t pixelClockHz) {
    RgbConfig config;
    config.reset = SharedReset;
    config.io3wire.line_config = {CommandCs, CommandClock, CommandData};
    config.panel.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR; // Vendor MADCTL 0x08
    config.init = {video::ep28062s::init, sizeof(video::ep28062s::init) / sizeof(VideoInitCommand)};
    config.displayOnInit = false; // The module sequence already sent DISPON and waited.

    auto &rgb = config.rgb;
    rgb.clk_src = LCD_CLK_SRC_PLL160M;
    rgb.pclk_gpio_num = GPIO_NUM_40;
    rgb.hsync_gpio_num = GPIO_NUM_35;
    rgb.vsync_gpio_num = GPIO_NUM_38;
    rgb.de_gpio_num = GPIO_NUM_44;
    // RGB565 data[0..15] = B0..4, G0..5, R0..4 at the glass connector.
    constexpr BoardPins pins = Board::defaults().pins;
    for (unsigned i = 0; i < 16; ++i) rgb.data_gpio_nums[i] = static_cast<gpio_num_t>(pins.data[i]);
    auto &timing = rgb.timings;
    timing.pclk_hz = pixelClockHz;
    timing.h_res = Board::defaults().width;
    timing.v_res = Board::defaults().height;
    timing.hsync_pulse_width = 2;
    timing.hsync_back_porch = 44;
    timing.hsync_front_porch = 46;
    timing.vsync_pulse_width = 2;
    timing.vsync_back_porch = 14;
    timing.vsync_front_porch = 16;
    timing.flags.pclk_active_neg = true;
    rgb.flags.fb_in_psram = true;
    rgb.dma_burst_size = 64;
    config.usePpa = true;
    config.frameAtomic = true;
    config.scanStats = scan;
    config.copyStats = copies;
    return config;
  }
};

} // namespace nice_gfx
#endif
