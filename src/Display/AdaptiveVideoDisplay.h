#pragma once
#include "FrameAccess.h"
#include "../Platform/ESP32/Composition/Esp32S31RgbPortrait.h"

namespace nice_gfx {

// Both borrowed backends outlive this facade. The board owns panel startup
// and scanout. Landscape keeps the physical backend and its accelerators.
template<uint16_t NativeWidth, uint16_t NativeHeight>
class AdaptiveVideoDisplay final : public NICE_GFX {
 public:
  using Portrait = Esp32S31RgbPortraitBackend<NativeHeight, NativeWidth>;
  AdaptiveVideoDisplay(Backend &physical, Portrait &portrait)
      : NICE_GFX(physical), physical_(physical), portrait_(portrait) {}

  Status selectOrientation(uint8_t direction) {
    if (direction > 1) return Status::Unsupported;
    if (direction == 0) return selectBackend(physical_);
    if (!portrait_.ready()) {
      const Status result = portrait_.begin();
      if (result != Status::Ok) return result;
    }
    return selectBackend(portrait_);
  }

 private:
  Backend &physical_;
  Portrait &portrait_;
};
}
