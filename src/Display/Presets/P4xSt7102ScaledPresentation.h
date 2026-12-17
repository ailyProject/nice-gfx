#pragma once
#include "../../Platform/ESP32/Video/P4MipiScaledPresentation.h"
#define NICE_GFX_P4X_ST7102_SCALED_PRESENTATION_AVAILABLE NICE_GFX_P4_MIPI_SCALED_PRESENTATION_AVAILABLE

#if NICE_GFX_P4X_ST7102_SCALED_PRESENTATION_AVAILABLE
#include "Osptek430St7102.h"

namespace nice_gfx {
template<int SceneWidth, int SceneHeight, bool Threaded = true, bool TripleScanout = true, bool CollectPacing = false,
         bool AllowNearFit = false, int MaxMargin = 4, bool Use64BytePpaBursts = false,
         int SceneStride = SceneWidth>
class P4xSt7102ScaledPresentation final
    : public P4MipiScaledPresentation<nice_gfx::Osptek430St7102, SceneWidth, SceneHeight, Threaded, TripleScanout, CollectPacing,
        AllowNearFit, MaxMargin, Use64BytePpaBursts, SceneStride> {};
}  // namespace nice_gfx
#endif
