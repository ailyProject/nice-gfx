#pragma once
#include "../../Display/Transport.h"
#include "Overlay.h"
#include <string.h>

#if defined(NICE_GFX_UI_KEYED_PIE) && NICE_GFX_UI_KEYED_PIE
#include "../ESP32/Acceleration/Rgb565P4BlendSafe.h"
namespace nice_gfx { namespace platform { namespace native_blend = rgb565_p4_blend; } }
#endif

// Compile-time backend selection lives in Platform. Operations are per region,
// with no virtual calls in the pixel loop. Unsupported operations leave the
// caller's existing CPU renderer responsible for the complete region.
#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#include "../ESP32/Acceleration/Rgb565PpaBlend.h"
#include "../ESP32/Acceleration/Rgb565NativeCopy.h"
namespace nice_gfx { namespace platform { namespace render_backend {
inline bool copyNativePixels(uint16_t *dst,const uint16_t *src,size_t pixels) {
  return rgb565_native_copy::copy(dst,src,pixels).ok;
}
#if NICE_GFX_S31_PPA_BLEND_AVAILABLE
inline size_t nativeCacheLineSize(const void *pixels) {return rgb565_ppa::cacheLineSize(pixels);}
#endif
using Stats = rgb565_ppa::Stats;
using DeviceContext = rgb565_ppa::Context;
} } }
#else
#include "SoftwareRenderBackend.h"
#endif

#if NICE_GFX_UI_RETAINED_CHART_CPU_CONTEXT
#include "NativePaintPolicy.h"
#else
namespace nice_gfx { namespace platform { namespace render_backend {
using Context = DeviceContext;
} } }
#endif
