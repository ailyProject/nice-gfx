// Public fixed-board display classes. Keep board construction and target
// selection here, wiring defaults in detail/BoardEntries.inc, and startup hooks in BoardHardware.h.
#pragma once
#include "SeeedEpaper.h"
#include "SeeedEpaperBoards.h"
#include "../Display.h"
#include "BoardRuntime.h"
#include "BoardTargets.h"
#include "PanelVariants.h"
#include "ModulePanels.h"
#include "../../Drivers/Display/GC9A01.h"
#include "../../Drivers/Display/ST7735.h"
#include "../../Drivers/Display/ST7789_Square.h"
#include "../../Drivers/Display/CH13613.h"
#include "BoardHardware.h"
#include "WifiduinoS31.h"
namespace nice_gfx {
namespace detail {
template<BoardPresetId Id, class Controller>
class FixedSpiBoard : public FixedBoardDisplay<SpiDisplay<Controller>, Id> {
  using Base = FixedBoardDisplay<SpiDisplay<Controller>, Id>;
 public:
  explicit FixedSpiBoard(uint32_t hz = Base::defaults().frequency, PanelOptions options = PanelOptions())
      : Base(Base::defaults().pins.cs, Base::defaults().pins.dc, Base::defaults().pins.reset,
             Base::defaults().pins.clock, Base::defaults().pins.mosi, Base::defaults().pins.miso,
             hz, options) {}
};

#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
template<BoardPresetId Id, class Controller>
class FixedQspiBoard : public FixedBoardDisplay<QspiDisplay<Controller>, Id> {
  using Base = FixedBoardDisplay<QspiDisplay<Controller>, Id>;
 public:
  explicit FixedQspiBoard(uint32_t hz = Base::defaults().frequency)
      : Base(Base::defaults().pins.cs, Base::defaults().pins.reset, Base::defaults().pins.clock,
             Base::defaults().pins.data[0], Base::defaults().pins.data[1],
             Base::defaults().pins.data[2], Base::defaults().pins.data[3], hz) {}
};
#endif
} // namespace detail

// Unsupported presets remain inspectable; constructing one fails at compile time.
template<BoardPresetId Id>class BoardDisplay {
 public:
  static constexpr bool available=false;
  static const BoardPresetInfo &preset(){return BoardPresetTraits<Id>::info();}
  template<class Check=void>BoardDisplay(){static_assert(detail::BoardUnavailable<Check>::value,
    "This board is pending/unsupported or unavailable on the selected target. See preset().notes and .fqbn.");}
};
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::CustomSpi> : public detail::FixedSpiBoard<BoardPresetId::CustomSpi, ILI9341> {
  using Base = detail::FixedSpiBoard<BoardPresetId::CustomSpi, ILI9341>;
 public:
  using Base::Base;
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32)
template<> class BoardDisplay<BoardPresetId::Esp32> : public detail::FixedSpiBoard<BoardPresetId::Esp32, ILI9341> {
  using Base = detail::FixedSpiBoard<BoardPresetId::Esp32, ILI9341>;
 public:
  using Base::Base;
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::Esp32S3Ili9341> : public detail::FixedSpiBoard<BoardPresetId::Esp32S3Ili9341, ILI9341> {
  using Base = detail::FixedSpiBoard<BoardPresetId::Esp32S3Ili9341, ILI9341>;
 public:
  using Base::Base;
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::OjAiotKitLcd> : public detail::FixedSpiBoard<BoardPresetId::OjAiotKitLcd, ST7789_Square> {
  using Base = detail::FixedSpiBoard<BoardPresetId::OjAiotKitLcd, ST7789_Square>;
 public:
  using Base::Base;
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::OjEsp32S3Basic> : public detail::FixedSpiBoard<BoardPresetId::OjEsp32S3Basic, ST7789_Square> {
  using Base = detail::FixedSpiBoard<BoardPresetId::OjEsp32S3Basic, ST7789_Square>;
 public:
  using Base::Base;
};
#endif
#if defined(ARDUINO_ARCH_RP2040)
template<> class BoardDisplay<BoardPresetId::Rp2040> : public detail::FixedSpiBoard<BoardPresetId::Rp2040, ILI9341> {
  using Base = detail::FixedSpiBoard<BoardPresetId::Rp2040, ILI9341>;
 public:
  using Base::Base;
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::SeeedXiaoEsp32S3Plus096> : public detail::FixedSpiBoard<BoardPresetId::SeeedXiaoEsp32S3Plus096, SeeedXiao096Panel> {
  using Base = detail::FixedSpiBoard<BoardPresetId::SeeedXiaoEsp32S3Plus096, SeeedXiao096Panel>;
 public:
  using Base::Base;
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::SeeedXiaoEsp32S3Plus114> : public detail::FixedSpiBoard<BoardPresetId::SeeedXiaoEsp32S3Plus114, ST7789_135x240> {
  using Base = detail::FixedSpiBoard<BoardPresetId::SeeedXiaoEsp32S3Plus114, ST7789_135x240>;
 public:
  using Base::Base;
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::SeeedXiaoEsp32S3Plus147> : public detail::FixedSpiBoard<BoardPresetId::SeeedXiaoEsp32S3Plus147, JD9853A_172x320> {
  using Base = detail::FixedSpiBoard<BoardPresetId::SeeedXiaoEsp32S3Plus147, JD9853A_172x320>;
 public:
  using Base::Base;
 protected:Status prepareBoard() override {return detail::boardOutput(43,true);} // Deselect SD on the shared LCD SPI bus.
};
#endif
#if !NICE_GFX_NATIVE_IDF && defined(SEEED_WIO_TERMINAL)
template<>class BoardDisplay<BoardPresetId::WioTerminal>:public detail::FixedBoardDisplay<ArduinoSpiDisplay<ILI9341>,BoardPresetId::WioTerminal> {
  using Base=detail::FixedBoardDisplay<ArduinoSpiDisplay<ILI9341>,BoardPresetId::WioTerminal>;
 public:
  explicit BoardDisplay(uint32_t hz = Base::defaults().frequency, PanelOptions options = PanelOptions())
      : Base(LCD_SPI, LCD_SS_PIN, LCD_DC, LCD_RESET, LCD_SCK_PIN, LCD_MOSI_PIN, LCD_MISO_PIN, hz, options) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::XiaoRound> : public detail::FixedSpiBoard<BoardPresetId::XiaoRound, GC9A01> {
  using Base = detail::FixedSpiBoard<BoardPresetId::XiaoRound, GC9A01>;
  static PanelOptions settings(PanelOptions options) {
    options.colorOrder = ColorOrder::BGR;
    options.inversion = 1;
    return options;
  }
 public:
  explicit BoardDisplay(uint32_t hz = Base::defaults().frequency, PanelOptions options = PanelOptions())
      : Base(hz, settings(options)) {}
 protected:Status prepareBoard() override {return detail::boardOutput(3,true);} // SD CS shares the SPI bus.
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32)
template<>class BoardDisplay<BoardPresetId::XueersiEsp32>:public detail::FixedBoardDisplay<OwnedDisplay<Esp32Spi,ST7735>,BoardPresetId::XueersiEsp32> {
  using Base=detail::FixedBoardDisplay<OwnedDisplay<Esp32Spi,ST7735>,BoardPresetId::XueersiEsp32>;
  static PanelOptions settings(PanelOptions options){options.colorOrder=ColorOrder::RGB;return options;}
  static Esp32SpiConfig configuration(uint32_t hz) {
    constexpr auto pins = Base::defaults().pins;
    Esp32SpiConfig c(SpiPins(pins.clock, pins.mosi, pins.miso, pins.cs, pins.dc));
    c.frequency = hz;
    c.host = SPI2_HOST;
    c.autoHost = false;
    return c;
  }
 public:
  explicit BoardDisplay(uint32_t hz = Base::defaults().frequency, PanelOptions options = PanelOptions())
      : Base(settings(options), Base::defaults().pins.reset, configuration(hz)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32C3)
template<>class BoardDisplay<BoardPresetId::Linkbit213Tricolor> {
 public:
  static constexpr bool available=false;
  static const BoardPresetInfo &preset(){return BoardPresetTraits<BoardPresetId::Linkbit213Tricolor>::info();}
  template<class Check=void>BoardDisplay(){static_assert(detail::BoardUnavailable<Check>::value,
    "Linkbit GDEY0213Z98 requires a native tricolor protocol that this NICE_GFX version does not implement.");}
};
#endif
namespace detail { template<SeeedEpaperBoard B>struct SeeedBoardIoStorage { SeeedEpaperBoardIo boardIo; SeeedBoardIoStorage():boardIo(B){} }; }
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedEe02Spectra133>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::EE02>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_1330_SPECTRA6>,BoardPresetId::SeeedEe02Spectra133> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_1330_SPECTRA6>,BoardPresetId::SeeedEe02Spectra133>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedEe02Spectra133>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedEe03103>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::EE03>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_1030_GRAY16>,BoardPresetId::SeeedEe03103> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_1030_GRAY16>,BoardPresetId::SeeedEe03103>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedEe03103>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedEe0475>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::EE04>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_750_BW>,BoardPresetId::SeeedEe0475> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_750_BW>,BoardPresetId::SeeedEe0475>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedEe0475>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedEe0575>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::EE05>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_750_BW>,BoardPresetId::SeeedEe0575> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_750_BW>,BoardPresetId::SeeedEe0575>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedEe0575>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedReterminalE1001>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::E1001>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_E1001>,BoardPresetId::SeeedReterminalE1001> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_E1001>,BoardPresetId::SeeedReterminalE1001>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedReterminalE1001>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedReterminalE1002>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::E1002>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_E1002>,BoardPresetId::SeeedReterminalE1002> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_E1002>,BoardPresetId::SeeedReterminalE1002>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedReterminalE1002>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedReterminalE1003>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::E1003>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_E1003>,BoardPresetId::SeeedReterminalE1003> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_E1003>,BoardPresetId::SeeedReterminalE1003>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedReterminalE1003>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedReterminalE1004>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::E1004>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_E1004>,BoardPresetId::SeeedReterminalE1004> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_E1004>,BoardPresetId::SeeedReterminalE1004>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedReterminalE1004>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedReterminalSticky>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::Sticky>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_STICKY>,BoardPresetId::SeeedReterminalSticky> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_RETERMINAL_STICKY>,BoardPresetId::SeeedReterminalSticky>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedReterminalSticky>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedTrmnl75Diy>:private detail::SeeedBoardIoStorage<SeeedEpaperBoard::EE04>,public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_750_BW>,BoardPresetId::SeeedTrmnl75Diy> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_750_BW>,BoardPresetId::SeeedTrmnl75Diy>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedTrmnl75Diy>(&this->boardIo)) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<>class BoardDisplay<BoardPresetId::SeeedXiao75Panel>:public detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_750_BW>,BoardPresetId::SeeedXiao75Panel> {
  using Base=detail::FixedBoardDisplay<NativeEpaperDisplay<seeed_profiles::P_750_BW>,BoardPresetId::SeeedXiao75Panel>;
 public:
  BoardDisplay() : Base(detail::seeedEpaperPreset<BoardPresetId::SeeedXiao75Panel>()) {}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
template<> class BoardDisplay<BoardPresetId::OjOjoy> : public detail::FixedQspiBoard<BoardPresetId::OjOjoy, CH13613> {
  using Base = detail::FixedQspiBoard<BoardPresetId::OjOjoy, CH13613>;
 public:
  using Base::Base;
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) && !NICE_GFX_NATIVE_IDF
template<> class BoardDisplay<BoardPresetId::EspMosaico> : public detail::FixedQspiBoard<BoardPresetId::EspMosaico, CO5300_Sequence2_QSPI> {
  using Base = detail::FixedQspiBoard<BoardPresetId::EspMosaico, CO5300_Sequence2_QSPI>;
 public:
  static constexpr bool available = detail::espMosaicoVariant;
  template<bool MatchesVariant = available>
  explicit BoardDisplay(uint32_t hz = Base::defaults().frequency) : Base(hz) {
    static_assert(MatchesVariant, "EspMosaicoDisplay requires the esp_mosaico Arduino variant.");
  }
};
#endif
#if SOC_LCD_RGB_SUPPORTED
namespace detail {
template<BoardPresetId Id, VideoController Controller>
using FixedRgbBoard = FixedBoardDisplay<RgbDisplay<Controller, BoardPresetTraits<Id>::defaults().width,
                                                   BoardPresetTraits<Id>::defaults().height>, Id>;

inline void configureRgb565Panel(RgbConfig &config, const BoardDefaults &board) {
  config.rgb.data_width = 16;
  for (unsigned i = 0; i < 16; ++i)
    config.rgb.data_gpio_nums[i] = static_cast<decltype(config.rgb.pclk_gpio_num)>(board.pins.data[i]);
  config.rgb.timings.h_res = board.width;
  config.rgb.timings.v_res = board.height;
}
} // namespace detail
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) && SOC_LCD_RGB_SUPPORTED
template<> class BoardDisplay<BoardPresetId::Esp32S31Korvo1>
    : private detail::RgbDiagnosticsStorage, public detail::FixedRgbBoard<BoardPresetId::Esp32S31Korvo1, VideoController::ST7262> {
  using Base = detail::FixedRgbBoard<BoardPresetId::Esp32S31Korvo1, VideoController::ST7262>;
  static RgbConfig configuration(VideoCopyStats *copy,VideoScanStats *scan) {
    RgbConfig c;c.createIo=false;c.rgb.flags.fb_in_psram=true;c.rgb.num_fbs=1;
    detail::configureRgb565Panel(c, defaults());
    c.rgb.pclk_gpio_num=static_cast<decltype(c.rgb.pclk_gpio_num)>(40);c.rgb.hsync_gpio_num=static_cast<decltype(c.rgb.hsync_gpio_num)>(44);c.rgb.vsync_gpio_num=static_cast<decltype(c.rgb.vsync_gpio_num)>(45);c.rgb.de_gpio_num=static_cast<decltype(c.rgb.de_gpio_num)>(43);c.rgb.disp_gpio_num=static_cast<decltype(c.rgb.disp_gpio_num)>(38);
    c.rgb.timings.pclk_hz=26000000;
    c.rgb.timings.hsync_pulse_width=1;
    c.rgb.timings.hsync_back_porch=40;
    c.rgb.timings.hsync_front_porch=20;
    c.rgb.timings.vsync_pulse_width=1;
    c.rgb.timings.vsync_back_porch=10;
    c.rgb.timings.vsync_front_porch=5;
    c.rgb.timings.flags.hsync_idle_low=false;
    c.rgb.timings.flags.vsync_idle_low=false;
    c.rgb.timings.flags.de_idle_high=false;
    c.rgb.timings.flags.pclk_active_neg=true;
    c.usePpa=true;c.copyStats=copy;c.scanStats=scan;c.frameAtomic=true;c.rgb.num_fbs=2;c.rgb.clk_src=LCD_CLK_SRC_PLL160M;c.rgb.dma_burst_size=64;c.rgb.bounce_buffer_size_px=0;
    return c;
  }
 public:BoardDisplay():detail::RgbDiagnosticsStorage(),Base(configuration(&copyStats_,&scanStats_)){}
  VideoCopyStats &copyStats(){return copyStats_;}
  VideoScanStats &scanStats(){return scanStats_;}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3) && SOC_LCD_RGB_SUPPORTED
template<> class BoardDisplay<BoardPresetId::WaveshareTouchLcd4B>
    : public detail::FixedRgbBoard<BoardPresetId::WaveshareTouchLcd4B, VideoController::ST7701> {
  using Base = detail::FixedRgbBoard<BoardPresetId::WaveshareTouchLcd4B, VideoController::ST7701>;
  I2cBus &bus_;
  static RgbConfig configuration(VideoWrite write,void *context) {
    RgbConfig c;c.createIo=false;c.rgb.flags.fb_in_psram=true;c.rgb.num_fbs=1;
    detail::configureRgb565Panel(c, defaults());
    c.rgb.pclk_gpio_num=static_cast<decltype(c.rgb.pclk_gpio_num)>(9);c.rgb.hsync_gpio_num=static_cast<decltype(c.rgb.hsync_gpio_num)>(46);c.rgb.vsync_gpio_num=static_cast<decltype(c.rgb.vsync_gpio_num)>(3);c.rgb.de_gpio_num=static_cast<decltype(c.rgb.de_gpio_num)>(17);c.rgb.disp_gpio_num=static_cast<decltype(c.rgb.disp_gpio_num)>(-1);
    c.rgb.timings.pclk_hz=16000000;
    c.rgb.timings.hsync_pulse_width=10;
    c.rgb.timings.hsync_back_porch=10;
    c.rgb.timings.hsync_front_porch=20;
    c.rgb.timings.vsync_pulse_width=10;
    c.rgb.timings.vsync_back_porch=10;
    c.rgb.timings.vsync_front_porch=10;
    c.rgb.timings.flags.hsync_idle_low=false;
    c.rgb.timings.flags.vsync_idle_low=false;
    c.rgb.timings.flags.de_idle_high=false;
    c.rgb.timings.flags.pclk_active_neg=false;
    detail::configureWaveshare4B(c,write,context);
    return c;
  }
 public:BoardDisplay(I2cBus &bus,VideoWrite write,void *context=nullptr):Base(configuration(write,context)),bus_(bus){}
  I2cBus &i2cBus(){return bus_;}
 protected:
  Status finishBoard() override {return this->setPixelClockHz(12000000);}
  bool backlightHigh() const override {return false;}
};
#endif
#if SOC_MIPI_DSI_SUPPORTED
namespace detail {
template<BoardPresetId Id, VideoController Controller>
using FixedMipiBoard = FixedBoardDisplay<MipiDisplay<Controller, BoardPresetTraits<Id>::defaults().width,
                                                     BoardPresetTraits<Id>::defaults().height>, Id>;
} // namespace detail
#endif
#if NICE_GFX_TARGET_ESP32P4X && SOC_MIPI_DSI_SUPPORTED
template<> class BoardDisplay<BoardPresetId::Esp32P4XC5FunctionEvBoard>
    : public detail::FixedMipiBoard<BoardPresetId::Esp32P4XC5FunctionEvBoard, VideoController::EK79007> {
  using Base = detail::FixedMipiBoard<BoardPresetId::Esp32P4XC5FunctionEvBoard, VideoController::EK79007>;
 public:
  // Reuse preset wiring/timings when choosing an alternate public MIPI sink.
  static MipiConfig configuration(){
    MipiConfig c;
    c.reset = defaults().pins.reset;
    c.dsi.num_data_lanes = 2;
    c.dsi.lane_bit_rate_mbps = 1000;
    c.dpi.dpi_clock_freq_mhz=48.0f;detail::configureP4xScanout(c);
    c.dpi.video_timing.h_size = defaults().width;
    c.dpi.video_timing.v_size = defaults().height;
    c.dpi.video_timing.hsync_pulse_width=10;
    c.dpi.video_timing.hsync_back_porch=120;
    c.dpi.video_timing.hsync_front_porch=120;
    c.dpi.video_timing.vsync_pulse_width=1;
    c.dpi.video_timing.vsync_back_porch=20;
    c.dpi.video_timing.vsync_front_porch=20;
    c.acquireLdo=true;c.ldo.chan_id=3;c.ldo.voltage_mv=2500;
    c.controller=VideoController::EK79007;
    return c;
  }
  explicit BoardDisplay(const MipiConfig &config=configuration())
      : Base(config), touch_(boardBus_, defaults().width, defaults().height,
                             defaults().touch.address, touchCalibration_) {}
  // The external I2C bus must outlive the display.
  explicit BoardDisplay(I2cBus &bus,const MipiConfig &config=configuration())
      : Base(config), touch_(bus, defaults().width, defaults().height,
                             defaults().touch.address, touchCalibration_) {}
  Status beginTouch(){
    const Status status=touch_.begin();
    if(status==Status::Ok)this->attachTouch(touch_);
    return status;
  }
  I2cBus &i2cBus(){return touch_.i2cBus();}
  Gt911 &touchController(){return touch_;}
 private:
  static constexpr uint16_t touchCalibration_[5]={0,1023,0,599,6};
  detail::BoardI2c boardBus_{defaults().touch.sda, defaults().touch.scl};
  detail::BoardGt911 touch_;
};
#endif
#if NICE_GFX_TARGET_ESP32P4X && SOC_MIPI_DSI_SUPPORTED
template<> class BoardDisplay<BoardPresetId::Jc1060P470CIWY>
    : public detail::FixedMipiBoard<BoardPresetId::Jc1060P470CIWY, VideoController::JD9165> {
  using Base = detail::FixedMipiBoard<BoardPresetId::Jc1060P470CIWY, VideoController::JD9165>;
 public:
  // Reuse preset wiring/timings when choosing an alternate public MIPI sink.
  static MipiConfig configuration(){
    MipiConfig c;
    c.reset = defaults().pins.reset;
    c.dsi.num_data_lanes = 2;
    c.dsi.lane_bit_rate_mbps = 750;
    c.dpi.dpi_clock_freq_mhz=52.0f;c.dpi.num_fbs=2;c.frameAtomic=true;
    c.dpi.video_timing.h_size = defaults().width;
    c.dpi.video_timing.v_size = defaults().height;
    c.dpi.video_timing.hsync_pulse_width=24;
    c.dpi.video_timing.hsync_back_porch=136;
    c.dpi.video_timing.hsync_front_porch=160;
    c.dpi.video_timing.vsync_pulse_width=2;
    c.dpi.video_timing.vsync_back_porch=21;
    c.dpi.video_timing.vsync_front_porch=12;
    c.acquireLdo=true;c.ldo.chan_id=3;c.ldo.voltage_mv=2500;
    c.init=VideoInitOverride(video::JD9165_JC1060_Init,sizeof(video::JD9165_JC1060_Init)/sizeof(VideoInitCommand));
    return c;
  }
 public:BoardDisplay():Base(configuration()){}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4) && SOC_MIPI_DSI_SUPPORTED
template<> class BoardDisplay<BoardPresetId::Jc4880P443CIW>
    : public detail::FixedMipiBoard<BoardPresetId::Jc4880P443CIW, VideoController::ST7701> {
  using Base = detail::FixedMipiBoard<BoardPresetId::Jc4880P443CIW, VideoController::ST7701>;
 public:
  // Reuse preset wiring/timings when choosing an alternate public MIPI sink.
  static MipiConfig configuration(){
    MipiConfig c;
    c.reset = defaults().pins.reset;
    c.dsi.num_data_lanes = 2;
    c.dsi.lane_bit_rate_mbps = 500;
    c.useDma2d=NICE_GFX_P4_SYSTEM_MODAL_ACCELERATION_DEFAULT!=0;
    c.dpi.dpi_clock_freq_mhz=34.0f;c.dpi.num_fbs=1;
    c.dpi.video_timing.h_size = defaults().width;
    c.dpi.video_timing.v_size = defaults().height;
    c.dpi.video_timing.hsync_pulse_width=12;
    c.dpi.video_timing.hsync_back_porch=42;
    c.dpi.video_timing.hsync_front_porch=42;
    c.dpi.video_timing.vsync_pulse_width=2;
    c.dpi.video_timing.vsync_back_porch=8;
    c.dpi.video_timing.vsync_front_porch=166;
    c.acquireLdo=true;c.ldo.chan_id=3;c.ldo.voltage_mv=2500;
    c.init=VideoInitOverride(video::ST7701_JC4880_Init,sizeof(video::ST7701_JC4880_Init)/sizeof(VideoInitCommand));
    return c;
  }
 public:BoardDisplay():Base(configuration()){}
  explicit BoardDisplay(const MipiConfig &config):Base(config){}
};
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) && SOC_LCD_RGB_SUPPORTED
template<> class BoardDisplay<BoardPresetId::WifiduinoS31> : public WifiduinoS31Display {
 public:
  using WifiduinoS31Display::WifiduinoS31Display;
};
#else
using WifiduinoS31Display = BoardDisplay<BoardPresetId::WifiduinoS31>;
#endif
using AiVoxDisplay=BoardDisplay<BoardPresetId::AiVox>;
using CubicCoreCarDisplay=BoardDisplay<BoardPresetId::CubicCoreCar>;
using CustomSpiDisplay=BoardDisplay<BoardPresetId::CustomSpi>;
using UnihikerK10Display=BoardDisplay<BoardPresetId::UnihikerK10>;
using EspMosaicoDisplay=BoardDisplay<BoardPresetId::EspMosaico>;
using Esp32P4XC5FunctionEvBoardDisplay=BoardDisplay<BoardPresetId::Esp32P4XC5FunctionEvBoard>;
using Esp32S31Korvo1Display=BoardDisplay<BoardPresetId::Esp32S31Korvo1>;
using Esp32Display=BoardDisplay<BoardPresetId::Esp32>;
using Esp32S3Ili9341Display=BoardDisplay<BoardPresetId::Esp32S3Ili9341>;
using HeltecWiFiLoRa32V3Display=BoardDisplay<BoardPresetId::HeltecWiFiLoRa32V3>;
using Jc1060P470CIWYDisplay=BoardDisplay<BoardPresetId::Jc1060P470CIWY>;
using Jc4880P443CIWDisplay=BoardDisplay<BoardPresetId::Jc4880P443CIW>;
using LilygoTDisplayS3Display=BoardDisplay<BoardPresetId::LilygoTDisplayS3>;
using Linkbit213TricolorDisplay=BoardDisplay<BoardPresetId::Linkbit213Tricolor>;
using LinkbitDisplay=BoardDisplay<BoardPresetId::Linkbit>;
using M5AtomS3Display=BoardDisplay<BoardPresetId::M5AtomS3>;
using M5CardputerDisplay=BoardDisplay<BoardPresetId::M5Cardputer>;
using M5CoreDisplay=BoardDisplay<BoardPresetId::M5Core>;
using M5Core2Display=BoardDisplay<BoardPresetId::M5Core2>;
using M5CoreInkDisplay=BoardDisplay<BoardPresetId::M5CoreInk>;
using M5CoreS3Display=BoardDisplay<BoardPresetId::M5CoreS3>;
using M5DialDisplay=BoardDisplay<BoardPresetId::M5Dial>;
using M5DinMeterDisplay=BoardDisplay<BoardPresetId::M5DinMeter>;
using M5FireDisplay=BoardDisplay<BoardPresetId::M5Fire>;
using M5PaperDisplay=BoardDisplay<BoardPresetId::M5Paper>;
using M5StationDisplay=BoardDisplay<BoardPresetId::M5Station>;
using M5StickCPlusDisplay=BoardDisplay<BoardPresetId::M5StickCPlus>;
using M5StickCPlus2Display=BoardDisplay<BoardPresetId::M5StickCPlus2>;
using M5StickCDisplay=BoardDisplay<BoardPresetId::M5StickC>;
using M5Tab5Display=BoardDisplay<BoardPresetId::M5Tab5>;
using M5ToughDisplay=BoardDisplay<BoardPresetId::M5Tough>;
using MPython2Display=BoardDisplay<BoardPresetId::MPython2>;
using MPython3Display=BoardDisplay<BoardPresetId::MPython3>;
using OjBadgeDisplay=BoardDisplay<BoardPresetId::OjBadge>;
using OjEasyVoiceLabDisplay=BoardDisplay<BoardPresetId::OjEasyVoiceLab>;
using OjAiotKitLcdDisplay=BoardDisplay<BoardPresetId::OjAiotKitLcd>;
using OjAiotKitOledDisplay=BoardDisplay<BoardPresetId::OjAiotKitOled>;
using OjEsp32S3BasicDisplay=BoardDisplay<BoardPresetId::OjEsp32S3Basic>;
using OjOjoyDisplay=BoardDisplay<BoardPresetId::OjOjoy>;
using Rp2040Display=BoardDisplay<BoardPresetId::Rp2040>;
using SeeedGroveBeginnerKitDisplay=BoardDisplay<BoardPresetId::SeeedGroveBeginnerKit>;
using SeeedEe02Spectra133Display=BoardDisplay<BoardPresetId::SeeedEe02Spectra133>;
using SeeedEe03103Display=BoardDisplay<BoardPresetId::SeeedEe03103>;
using SeeedEe0475Display=BoardDisplay<BoardPresetId::SeeedEe0475>;
using SeeedEe0575Display=BoardDisplay<BoardPresetId::SeeedEe0575>;
using SeeedReterminalE1001Display=BoardDisplay<BoardPresetId::SeeedReterminalE1001>;
using SeeedReterminalE1002Display=BoardDisplay<BoardPresetId::SeeedReterminalE1002>;
using SeeedReterminalE1003Display=BoardDisplay<BoardPresetId::SeeedReterminalE1003>;
using SeeedReterminalE1004Display=BoardDisplay<BoardPresetId::SeeedReterminalE1004>;
using SeeedReterminalStickyDisplay=BoardDisplay<BoardPresetId::SeeedReterminalSticky>;
using SeeedTrmnl75DiyDisplay=BoardDisplay<BoardPresetId::SeeedTrmnl75Diy>;
using SeeedXiaoEsp32S3Plus096Display=BoardDisplay<BoardPresetId::SeeedXiaoEsp32S3Plus096>;
using SeeedXiaoEsp32S3Plus114Display=BoardDisplay<BoardPresetId::SeeedXiaoEsp32S3Plus114>;
using SeeedXiaoEsp32S3Plus147Display=BoardDisplay<BoardPresetId::SeeedXiaoEsp32S3Plus147>;
using SeeedXiao75PanelDisplay=BoardDisplay<BoardPresetId::SeeedXiao75Panel>;
using WaveshareTouchLcd4B=BoardDisplay<BoardPresetId::WaveshareTouchLcd4B>;
using WioTerminalDisplay=BoardDisplay<BoardPresetId::WioTerminal>;
using XiaoRoundDisplay=BoardDisplay<BoardPresetId::XiaoRound>;
using XueersiEsp32Display=BoardDisplay<BoardPresetId::XueersiEsp32>;
#if !NICE_GFX_NATIVE_IDF
using ILI9341_240x320_ARDUINO_SPI=ArduinoSpiDisplay<ILI9341>;
#endif
#if defined(SEEED_WIO_TERMINAL) && !NICE_GFX_NATIVE_IDF
// Historical spelling for the fixed Wio Terminal wiring.
using ILI9341_240x320_SAMD_SPI=WioTerminalDisplay;
#endif
#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
using CH13613_480x480_QSPI=QspiDisplay<CH13613>;
// Historical spellings for the fixed OJoy wiring.
using CH13613_480x480_ESP32S3=OjOjoyDisplay;
using OSPTEK_CH13613_480x480_ESP32S3=OjOjoyDisplay;
#endif
} // namespace nice_gfx
using AiVoxDisplay=nice_gfx::AiVoxDisplay;
using CubicCoreCarDisplay=nice_gfx::CubicCoreCarDisplay;
using CustomSpiDisplay=nice_gfx::CustomSpiDisplay;
using UnihikerK10Display=nice_gfx::UnihikerK10Display;
using EspMosaicoDisplay=nice_gfx::EspMosaicoDisplay;
using Esp32P4XC5FunctionEvBoardDisplay=nice_gfx::Esp32P4XC5FunctionEvBoardDisplay;
using Esp32S31Korvo1Display=nice_gfx::Esp32S31Korvo1Display;
using Esp32Display=nice_gfx::Esp32Display;
using Esp32S3Ili9341Display=nice_gfx::Esp32S3Ili9341Display;
using HeltecWiFiLoRa32V3Display=nice_gfx::HeltecWiFiLoRa32V3Display;
using Jc1060P470CIWYDisplay=nice_gfx::Jc1060P470CIWYDisplay;
using Jc4880P443CIWDisplay=nice_gfx::Jc4880P443CIWDisplay;
using LilygoTDisplayS3Display=nice_gfx::LilygoTDisplayS3Display;
using Linkbit213TricolorDisplay=nice_gfx::Linkbit213TricolorDisplay;
using LinkbitDisplay=nice_gfx::LinkbitDisplay;
using M5AtomS3Display=nice_gfx::M5AtomS3Display;
using M5CardputerDisplay=nice_gfx::M5CardputerDisplay;
using M5CoreDisplay=nice_gfx::M5CoreDisplay;
using M5Core2Display=nice_gfx::M5Core2Display;
using M5CoreInkDisplay=nice_gfx::M5CoreInkDisplay;
using M5CoreS3Display=nice_gfx::M5CoreS3Display;
using M5DialDisplay=nice_gfx::M5DialDisplay;
using M5DinMeterDisplay=nice_gfx::M5DinMeterDisplay;
using M5FireDisplay=nice_gfx::M5FireDisplay;
using M5PaperDisplay=nice_gfx::M5PaperDisplay;
using M5StationDisplay=nice_gfx::M5StationDisplay;
using M5StickCPlusDisplay=nice_gfx::M5StickCPlusDisplay;
using M5StickCPlus2Display=nice_gfx::M5StickCPlus2Display;
using M5StickCDisplay=nice_gfx::M5StickCDisplay;
using M5Tab5Display=nice_gfx::M5Tab5Display;
using M5ToughDisplay=nice_gfx::M5ToughDisplay;
using MPython2Display=nice_gfx::MPython2Display;
using MPython3Display=nice_gfx::MPython3Display;
using OjBadgeDisplay=nice_gfx::OjBadgeDisplay;
using OjEasyVoiceLabDisplay=nice_gfx::OjEasyVoiceLabDisplay;
using OjAiotKitLcdDisplay=nice_gfx::OjAiotKitLcdDisplay;
using OjAiotKitOledDisplay=nice_gfx::OjAiotKitOledDisplay;
using OjEsp32S3BasicDisplay=nice_gfx::OjEsp32S3BasicDisplay;
using OjOjoyDisplay=nice_gfx::OjOjoyDisplay;
using Rp2040Display=nice_gfx::Rp2040Display;
using SeeedGroveBeginnerKitDisplay=nice_gfx::SeeedGroveBeginnerKitDisplay;
using SeeedEe02Spectra133Display=nice_gfx::SeeedEe02Spectra133Display;
using SeeedEe03103Display=nice_gfx::SeeedEe03103Display;
using SeeedEe0475Display=nice_gfx::SeeedEe0475Display;
using SeeedEe0575Display=nice_gfx::SeeedEe0575Display;
using SeeedReterminalE1001Display=nice_gfx::SeeedReterminalE1001Display;
using SeeedReterminalE1002Display=nice_gfx::SeeedReterminalE1002Display;
using SeeedReterminalE1003Display=nice_gfx::SeeedReterminalE1003Display;
using SeeedReterminalE1004Display=nice_gfx::SeeedReterminalE1004Display;
using SeeedReterminalStickyDisplay=nice_gfx::SeeedReterminalStickyDisplay;
using SeeedTrmnl75DiyDisplay=nice_gfx::SeeedTrmnl75DiyDisplay;
using SeeedXiaoEsp32S3Plus096Display=nice_gfx::SeeedXiaoEsp32S3Plus096Display;
using SeeedXiaoEsp32S3Plus114Display=nice_gfx::SeeedXiaoEsp32S3Plus114Display;
using SeeedXiaoEsp32S3Plus147Display=nice_gfx::SeeedXiaoEsp32S3Plus147Display;
using SeeedXiao75PanelDisplay=nice_gfx::SeeedXiao75PanelDisplay;
using WaveshareTouchLcd4B=nice_gfx::WaveshareTouchLcd4B;
using WioTerminalDisplay=nice_gfx::WioTerminalDisplay;
using XiaoRoundDisplay=nice_gfx::XiaoRoundDisplay;
using XueersiEsp32Display=nice_gfx::XueersiEsp32Display;
#if !NICE_GFX_NATIVE_IDF
using ILI9341_240x320_ARDUINO_SPI=nice_gfx::ILI9341_240x320_ARDUINO_SPI;
#endif
#if defined(SEEED_WIO_TERMINAL) && !NICE_GFX_NATIVE_IDF
using ILI9341_240x320_SAMD_SPI=nice_gfx::ILI9341_240x320_SAMD_SPI;
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
using CH13613_480x480_ESP32S3=nice_gfx::CH13613_480x480_ESP32S3;
using OSPTEK_CH13613_480x480_ESP32S3=nice_gfx::OSPTEK_CH13613_480x480_ESP32S3;
#endif
