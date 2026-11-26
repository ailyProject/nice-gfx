#pragma once
#include <stdint.h>

namespace nice_gfx { namespace rgb565_zoom {

// Preserve the runtime's asymmetric nearest sampling. X uses a floored Q16
// step and Y uses exact integer division. Coordinates are window-relative and
// source/target dimensions are positive compiled page extents.
inline uint32_t cachedZoomStepX(int32_t sourceWidth,int32_t targetWidth) {
  return (uint32_t(sourceWidth)<<16)/uint32_t(targetWidth);
}
inline uint32_t cachedZoomSourceX(int32_t x,uint32_t step) {
  return (uint32_t(x)*step)>>16;
}
inline uint32_t cachedZoomSourceY(int32_t y,int32_t sourceHeight,int32_t targetHeight) {
  return uint32_t(uint64_t(y)*uint32_t(sourceHeight)/uint32_t(targetHeight));
}

}}
