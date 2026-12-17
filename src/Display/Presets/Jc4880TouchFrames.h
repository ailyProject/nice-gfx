#pragma once
#include "../../Drivers/Touch/GT911.h"
#include "../../Drivers/Touch/TouchFrameQueue.h"
#include "../../Drivers/Touch/ViewportTouch.h"
#include "BoardDefaults.h"
#include "../../Platform/ESP32/Input/TouchPolling.h"

namespace nice_gfx {
using Jc4880LandscapeViewport=DisplayViewport<800,480,480,800,true>;
class Jc4880TouchFrames : public ViewportTouch<Gt911,Jc4880LandscapeViewport> {
  using Base=ViewportTouch<Gt911,Jc4880LandscapeViewport>;
  using Board = BoardPresetTraits<BoardPresetId::Jc4880P443CIW>;
 public:
  explicit Jc4880TouchFrames(TouchI2cBus &bus,uint8_t address=Board::defaults().touch.address,
                             uint16_t nativeWidth=Board::defaults().width,uint16_t nativeHeight=Board::defaults().height,
                             MapPoint mapPoint=Jc4880LandscapeViewport::toLogical)
      : Base(bus,nativeWidth,nativeHeight,address) {mapPoint_=mapPoint;}
};
using Jc4880TouchQueue=TouchFrameQueue<Gt911::Frame,Jc4880TouchFrames::Width,Jc4880TouchFrames::Height>;
#if defined(ARDUINO_ARCH_ESP32)
using Jc4880BufferedTouchFrames=BufferedTouchFrames<Jc4880TouchFrames>;
#endif
} // namespace nice_gfx
