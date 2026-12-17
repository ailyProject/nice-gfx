#pragma once
#include "../../Platform/ESP32/Video/P4MipiScaledPresentation.h"
#define NICE_GFX_JC4880_SCALED_PRESENTATION_AVAILABLE NICE_GFX_P4_MIPI_SCALED_PRESENTATION_AVAILABLE

#if NICE_GFX_JC4880_SCALED_PRESENTATION_AVAILABLE
#include "BoardPresets.h"

namespace nice_gfx {
namespace detail {
struct Jc4880Scanout {
  static constexpr int NativeWidth = 480, NativeHeight = 800;
  static nice_gfx::MipiConfig configuration() {
    auto config = nice_gfx::Jc4880P443CIWDisplay::configuration();
    config.controller = nice_gfx::VideoController::ST7701;
    return config;
  }
};
}  // namespace detail

template<int SceneWidth, int SceneHeight, bool Threaded = true, bool TripleScanout = true, bool CollectPacing = false,
         bool AllowNearFit = false, int MaxMargin = 4, bool Use64BytePpaBursts = false,
         int SceneStride = SceneWidth>
class Jc4880ScaledPresentation final
    : public P4MipiScaledPresentation<detail::Jc4880Scanout, SceneWidth, SceneHeight, Threaded, TripleScanout, CollectPacing,
        AllowNearFit, MaxMargin, Use64BytePpaBursts, SceneStride> {};
}  // namespace nice_gfx
#endif
