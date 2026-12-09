#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

// Accept the original build flag for applications that include both public APIs.
#if defined(NICE_GAME_NEAREST_SCANOUT_AB) && !defined(NICE_GFX_NEAREST_SCANOUT_AB)
#define NICE_GFX_NEAREST_SCANOUT_AB NICE_GAME_NEAREST_SCANOUT_AB
#endif
#if defined(NICE_GFX_NEAREST_SCANOUT_AB) && NICE_GFX_NEAREST_SCANOUT_AB
#include <atomic>
#endif

namespace nice_gfx {
namespace detail {

#if defined(NICE_GFX_NEAREST_SCANOUT_AB) && NICE_GFX_NEAREST_SCANOUT_AB
inline std::atomic<bool> nearestReplayFast{true};
inline std::atomic<unsigned> nearestReplayFrames{0};
inline void setNearestReplayEnabled(bool enabled) {
  nearestReplayFrames.store(0);
  nearestReplayFast.store(enabled);
}
inline unsigned nearestReplayHits() { return nearestReplayFrames.load(); }
#endif

// In portrait memory a scanline goes up a source column. At 320 -> 480
// two source rows produce three output pixels in the order high, low, low.
// Expand a short run in local RAM so writes to PSRAM are contiguous.
template<int Stride>
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O3")))
#endif
inline void nearestRotated534(const uint16_t* source, uint16_t* portrait) {
  constexpr int pairsPerStrip = 32;
  constexpr int stripWidth = 3 * pairsPerStrip;
  alignas(16) uint16_t strip[stripWidth];
  for (int left = 0; left < 480; left += stripWidth) {
    const uint16_t* highRow = source + (319 - left / 3 * 2) * Stride;
    int previousColumn = -1;
    for (int y = 0; y < 800; ++y) {
      const int column = y * 534 / 800;
      if (column != previousColumn) {
        for (int pair = 0; pair < pairsPerStrip; ++pair) {
          const uint16_t* high = highRow - pair * (2 * Stride) + column;
          const uint16_t low = high[-Stride];
          strip[3 * pair] = *high;
          strip[3 * pair + 1] = low;
          strip[3 * pair + 2] = low;
        }
        previousColumn = column;
      }
      std::memcpy(portrait + y * 480 + left, strip, sizeof(strip));
    }
  }
}

// This is the same orientation as the common 270° PPA transfer.
// A tile keeps adjacent source columns and destination scanlines in cache.
template<int Width, int Height, int Stride, int PanelWidth, int PanelHeight>
void nearestRotatedScanout(const uint16_t* source, uint16_t* portrait) {
  static_assert(Width>0 && Height>0 && Stride>=Width && PanelWidth>0 && PanelHeight>0);
  if constexpr (Width == 534 && Height == 320 && PanelWidth == 800 && PanelHeight == 480) {
#if defined(NICE_GFX_NEAREST_SCANOUT_AB) && NICE_GFX_NEAREST_SCANOUT_AB
    if (nearestReplayFast.load()) {
      nearestReplayFrames.fetch_add(1);
      nearestRotated534<Stride>(source, portrait);
      return;
    }
#else
    nearestRotated534<Stride>(source, portrait);
    return;
#endif
  }
  static constexpr auto SourceX = [] {
    std::array<int,PanelWidth> result{};
    for (int x=0; x<PanelWidth; ++x) result[x] = x*Width/PanelWidth;
    return result;
  }();
  static constexpr auto SourceRow = [] {
    std::array<std::size_t,PanelHeight> result{};
    for (int x=0; x<PanelHeight; ++x) {
      result[x] = std::size_t((PanelHeight-1-x)*Height/PanelHeight)*Stride;
    }
    return result;
  }();

  constexpr int TileRows = 8, TileColumns = 32;
  for (int top=0; top<PanelWidth; top+=TileRows) {
    for (int left=0; left<PanelHeight; left+=TileColumns) {
      const int bottom = std::min(top+TileRows,PanelWidth);
      const int right = std::min(left+TileColumns,PanelHeight);
      for (int row=top; row<bottom; ++row) {
        auto* output = portrait+std::size_t(row)*PanelHeight;
        const auto* column = source+SourceX[row];
        for (int x=left; x<right; ++x) output[x] = column[SourceRow[x]];
      }
    }
  }
}

}  // namespace detail
}  // namespace nice_gfx
