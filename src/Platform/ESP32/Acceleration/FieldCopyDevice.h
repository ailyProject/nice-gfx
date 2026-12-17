#pragma once
#include "Rgb565Dma2dCopy.h"
#include "../../Common/RenderBackend.h"

namespace nice_gfx {
// Each raster worker owns a separate instance. Both engines synchronously
// release source rows before copyIntoNative returns. A fault after a transfer
// is accepted propagates to the renderer, which discards the affected frame.
class FieldCopyDevice {
  nice_gfx::platform::rgb565_dma2d::Context dma_{true, true};
  nice_gfx::platform::render_backend::Context ppa_;
  bool preferDma_ = false;
public:
  void preferDma(bool enabled) { preferDma_ = enabled; }
  void closeFromWorker() { (void)dma_.end(); }
  const auto& dmaStats() const { return dma_.stats(); }
  const auto& ppaStats() const { return ppa_.stats(); }
  bool canCopyIntoNative(const nice_gfx::NativeFramebuffer& target, int x, int y,
      nice_gfx::PixelView source, size_t bytes, size_t sx, size_t sy, size_t w, size_t h) const {
    return (preferDma_ && dma_.canCopyIntoNative(target, x, y, source, bytes, sx, sy, w, h)) ||
      ppa_.canCopyIntoNative(target, x, y, source, bytes, sx, sy, w, h);
  }
  nice_gfx::Status copyIntoNative(const nice_gfx::NativeFramebuffer& target, int x, int y,
      nice_gfx::PixelView source, size_t bytes, size_t sx, size_t sy, size_t w, size_t h) {
    if (preferDma_ && dma_.canCopyIntoNative(target, x, y, source, bytes, sx, sy, w, h)) {
      const auto status = dma_.copyIntoNative(target, x, y, source, bytes, sx, sy, w, h);
      if (status != nice_gfx::Status::Unsupported) return status;
    }
    return ppa_.copyIntoNative(target, x, y, source, bytes, sx, sy, w, h);
  }
};
} // namespace nice_gfx
