#pragma once
#include "../VideoDisplay.h"

#if defined(CONFIG_IDF_TARGET_ESP32S31) && SOC_LCD_RGB_SUPPORTED
#include "../../Drivers/Display/Video/ST7701_EP28062S.h"

namespace nice_gfx {

// Wifiduino S31, V1.2 carrier and EP28062S 2.8-inch RGB adapter.
class WifiduinoS31Display : public RgbDisplay<VideoController::ST7701, 480, 640> {
  using Base = RgbDisplay<VideoController::ST7701, 480, 640>;

 public:
  static constexpr int TouchSda = 6, TouchScl = 7;
  static constexpr int SharedReset = 33, Backlight = 42;
  static constexpr int CommandCs = 25, CommandClock = 8, CommandData = 34;
  // Keep the EP28062S vendor porches: 572 clocks/line, 672 lines/frame.
  static constexpr uint32_t DefaultPixelClockHz = 572u * 672u * 60u;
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
    const gpio_num_t pins[] = {GPIO_NUM_9, GPIO_NUM_10, GPIO_NUM_11, GPIO_NUM_12, GPIO_NUM_13,
                               GPIO_NUM_14, GPIO_NUM_15, GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18, GPIO_NUM_19,
                               GPIO_NUM_20, GPIO_NUM_21, GPIO_NUM_22, GPIO_NUM_23, GPIO_NUM_24};
    for (unsigned i = 0; i < 16; ++i) rgb.data_gpio_nums[i] = pins[i];
    auto &timing = rgb.timings;
    timing.pclk_hz = pixelClockHz;
    timing.h_res = 480;
    timing.v_res = 640;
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
