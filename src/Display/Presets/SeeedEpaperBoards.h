#pragma once
#include "BoardDefaults.h"
#include "../Backends/NativeEpaperPlatformIo.h"
namespace nice_gfx {
// ESP32-S3 board GPIOs from the board schematics. XIAO Breakout /
// Driver and nRF EN boards use their core's D-pin aliases; wire those explicitly.
enum class SeeedEpaperBoard:uint8_t{EE02,EE03,EE04,EE05,E1001,E1002,E1003,E1004,Sticky};
namespace detail {
template<BoardPresetId Id>
inline NativeEpaperConfig seeedEpaperPreset(NativeEpaperIo *io = nullptr) {
  constexpr BoardDefaults board = BoardPresetTraits<Id>::defaults();
  NativeEpaperConfig config;
  config.io = io;
  config.busClockHz = board.frequency;
  config.pins.clock = board.pins.clock;
  config.pins.mosi = board.pins.mosi;
  config.pins.miso = board.pins.miso;
  config.pins.cs = board.pins.cs;
  config.pins.dc = board.pins.dc;
  config.pins.reset = board.pins.reset;
  config.pins.busy = board.pins.busy;
  if (Id == BoardPresetId::SeeedEe02Spectra133) config.pins.extraCs[0] = 41;
  if (Id == BoardPresetId::SeeedReterminalE1004) config.pins.extraCs[0] = 2;
  return config;
}
} // namespace detail

inline NativeEpaperConfig seeedEpaperConfig(SeeedEpaperBoard board){
  using Id = BoardPresetId;
  switch (board) {
    case SeeedEpaperBoard::EE02: return detail::seeedEpaperPreset<Id::SeeedEe02Spectra133>();
    case SeeedEpaperBoard::EE03: return detail::seeedEpaperPreset<Id::SeeedEe03103>();
    case SeeedEpaperBoard::EE05: return detail::seeedEpaperPreset<Id::SeeedEe0575>();
    case SeeedEpaperBoard::E1001: return detail::seeedEpaperPreset<Id::SeeedReterminalE1001>();
    case SeeedEpaperBoard::E1002: return detail::seeedEpaperPreset<Id::SeeedReterminalE1002>();
    case SeeedEpaperBoard::E1003: {
      auto config = detail::seeedEpaperPreset<Id::SeeedReterminalE1003>();
      // The standalone configuration leaves reset to the caller.
      config.pins.reset = -1;
      return config;
    }
    case SeeedEpaperBoard::E1004: return detail::seeedEpaperPreset<Id::SeeedReterminalE1004>();
    case SeeedEpaperBoard::Sticky: return detail::seeedEpaperPreset<Id::SeeedReterminalSticky>();
    case SeeedEpaperBoard::EE04:
    default: return detail::seeedEpaperPreset<Id::SeeedEe0475>();
  }
}
// Pass this object's address as config.io. It must outlive the display.
// Power nets are enabled only at begin(), never during global construction.
class SeeedEpaperBoardIo:public NativeEpaperPlatformIo{
 public:
  explicit SeeedEpaperBoardIo(SeeedEpaperBoard board):board_(board){}
  Status begin(const NativeEpaperProfile&p,const NativeEpaperConfig&c)override{
    Status s=NativeEpaperPlatformIo::begin(p,c);if(s!=Status::Ok)return s;
    auto output=[&](int pin,bool high){if(s==Status::Ok)s=setOutput(pin,high);};
    switch(board_){
      case SeeedEpaperBoard::EE02:case SeeedEpaperBoard::EE03:case SeeedEpaperBoard::EE04:case SeeedEpaperBoard::EE05:output(43,true);break;
      case SeeedEpaperBoard::E1001:case SeeedEpaperBoard::E1002:output(14,true);output(16,true);break;
      case SeeedEpaperBoard::E1003:output(14,true);output(39,true);output(21,true);output(11,true);break;
      case SeeedEpaperBoard::E1004:output(14,true);output(16,true);output(12,true);break;
      case SeeedEpaperBoard::Sticky:output(8,true);output(10,true);output(47,true);break;
    }
    // The backend supplies the nonblocking power-settle interval.
    if(s!=Status::Ok)end();return s;
  }
 private:SeeedEpaperBoard board_;
};
}
