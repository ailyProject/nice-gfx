#pragma once

#include "../../../Display/Backend.h"
#include <esp_heap_caps.h>
#include <cstring>

namespace nice_gfx {

// Map a fixed logical viewport over a P4 MIPI DPI back buffer. This sink
// keeps the native pitch for direct paint and stages when mapping is unavailable.
template<uint16_t Width, uint16_t Height, uint16_t Left, uint16_t Top>
class MipiViewportBackend final : public nice_gfx::Backend {
  using Status = nice_gfx::Status;
  using DirtyRect = nice_gfx::DirtyRect;
  using PixelView = nice_gfx::PixelView;
  using NativeFramebuffer = nice_gfx::NativeFramebuffer;

 public:
  explicit MipiViewportBackend(nice_gfx::Backend &panel) : panel_(panel) {}
  ~MipiViewportBackend() override { heap_caps_free(viewport_); }

  Status begin() override {
    if (!panel_.ready()) return Status::NotInitialized;
    if (panel_.rotation() || uint32_t(Left) + Width > panel_.width() ||
        uint32_t(Top) + Height > panel_.height()) return Status::InvalidArgument;
    return Status::Ok;
  }
  void end() override {
    panel_.end();
    heap_caps_free(viewport_);
    viewport_ = nullptr;
    closeMapping();
  }

  bool ready() const override { return panel_.ready(); }
  uint16_t width() const override { return Width; }
  uint16_t height() const override { return Height; }
  uint8_t rotation() const override { return 0; }
  Status setRotation(uint8_t value) override { return value ? Status::Unsupported : Status::Ok; }
  Status status() const override { return panel_.status(); }
  bool refreshBusy() const override { return panel_.refreshBusy(); }
  bool frameOpen() const override { return panel_.frameOpen(); }
  Status poll(uint32_t now) override { return panel_.poll(now); }
  Status beginWrite() override { return panel_.beginWrite(); }
  Status finish() override { return panel_.finish(); }
  bool supportsFrameBlit() const override { return panel_.supportsFrameBlit(); }

  Status beginFrame(const DirtyRect *damage, size_t count) override {
    return beginViewportFrame(damage, count, false);
  }

  Status beginRepaintFrame(const DirtyRect *damage, size_t count) override {
    if (!count || frameOpen()) return Status::Unsupported;
    return beginViewportFrame(damage, count, true);
  }

  uint32_t directFrames() const { return directFrames_; }
  uint32_t stagedFrames() const { return stagedFrames_; }
  uint64_t uploadedPixels() const { return uploadedPixels_; }

  Status mapNativeFramebuffer(NativeFramebuffer &frame) override {
    frame = {};
    if (!frameOpen() || !damageCount_) return Status::Unsupported;
    if (mapping_.pixels) {
      frame = mapping_;
      return Status::Ok;
    }

    NativeFramebuffer native;
    const auto status = panel_.mapNativeFramebuffer(native);
    if (status != Status::Ok && status != Status::Unsupported) return status;
    if (status == Status::Ok && mapViewport(native, mapping_)) {
      directMapping_ = true;
    } else {
      if (!viewport_) {
        // Keep a complete row available for a cache sync from a cropped X.
        viewport_ = static_cast<uint16_t *>(heap_caps_aligned_alloc(
            64, FrameBytes + Width * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!viewport_) return Status::Unsupported;
      }
      mapping_ = {viewport_, Width, Height, Width, FrameBytes};
    }
    frame = mapping_;
    return Status::Ok;
  }

  Status commitFrame() override {
    const bool staged = mapping_.pixels && !directMapping_;
    uint64_t uploaded = 0;
    if (staged) {
      for (size_t index = 0; index < damageCount_; ++index) {
        const auto &area = damage_[index];
        const auto *first = viewport_ + size_t(area.y) * Width + area.x;
        const auto upload = panel_.flush(Left + area.x, Top + area.y,
            {first, size_t(area.width), size_t(area.height), Width}, false);
        if (upload != Status::Ok) {
          abortFrame();
          return upload;
        }
        uploaded += area.pixels();
      }
    }
    const auto result = panel_.commitFrame();
    if (result == Status::Ok) {
      if (directMapping_) ++directFrames_;
      if (staged) ++stagedFrames_;
      uploadedPixels_ += uploaded;
    }
    if (result == Status::Ok || !frameOpen()) closeMapping();
    return result;
  }

  Status abortFrame() override {
    closeMapping();
    return panel_.abortFrame();
  }

  PixelView presentedPixels() const override { return crop(panel_.presentedPixels()); }
  PixelView previousAtomicRgbPixels() const override { return crop(panel_.previousAtomicRgbPixels()); }

  bool copyPreviousAtomicRgb(const DirtyRect &target, int32_t sourceX, int32_t sourceY) override {
    if (!directMapping_ || !inside(target) || !inside({sourceX, sourceY, target.width, target.height}))
      return false;
    return panel_.copyPreviousAtomicRgb(offset(target), Left + sourceX, Top + sourceY);
  }
  Status copyPreviousAtomicRgbWhile(const DirtyRect &target,int32_t sourceX,int32_t sourceY,
                                    AtomicCopyWork work,void *context) override {
    if(!directMapping_||!inside(target)||!inside({sourceX,sourceY,target.width,target.height}))
      return Status::Unsupported;
    return panel_.copyPreviousAtomicRgbWhile(offset(target),Left+sourceX,Top+sourceY,work,context);
  }

  Status flush(int32_t x, int32_t y, PixelView pixels, bool async = true) override {
    if (!pixels.valid() || pixels.width > Width || pixels.height > Height ||
        !inside({x, y, int32_t(pixels.width), int32_t(pixels.height)})) return Status::InvalidArgument;
    if (!mapping_.pixels || directMapping_) return panel_.flush(Left + x, Top + y, pixels, async);

    auto *dest = viewport_ + size_t(y) * Width + x;
    const auto *source = pixels.data;
    for (size_t row = 0; row < pixels.height; ++row, dest += Width, source += 2 * pixels.stride) {
      if (pixels.order == nice_gfx::PixelOrder::Native) {
        std::memcpy(dest, source, pixels.width * sizeof(uint16_t));
      } else {
        for (size_t col = 0; col < pixels.width; ++col) dest[col] = uint16_t(source[col * 2] << 8 | source[col * 2 + 1]);
      }
    }
    return Status::Ok;
  }

  Status window(int32_t left, int32_t top, int32_t right, int32_t bottom) override {
    if (mapping_.pixels && !directMapping_) return Status::Unsupported;
    if (left < 0 || top < 0 || left > right || top > bottom || right >= Width || bottom >= Height)
      return Status::InvalidArgument;
    return panel_.window(Left + left, Top + top, Left + right, Top + bottom);
  }
  Status pixels(PixelView view, bool async = false) override { return panel_.pixels(view, async); }
  Status fill(uint16_t color, uint32_t count) override { return panel_.fill(color, count); }

 private:
  static_assert(Width > 0 && Height > 0, "A viewport must have positive dimensions.");
  static_assert(size_t(Width) <= SIZE_MAX / Height / sizeof(uint16_t), "Viewport exceeds addressable memory.");
  static constexpr size_t MaxDamage = 16;
  static constexpr size_t FrameBytes = size_t(Width) * Height * sizeof(uint16_t);
  static constexpr size_t CacheLineBytes = 64;

  Status beginViewportFrame(const DirtyRect *damage, size_t count, bool repaint) {
    if ((!damage && count) || count > MaxDamage) return Status::InvalidArgument;
    DirtyRect translated[MaxDamage];
    for (size_t index = 0; index < count; ++index) {
      if (!inside(damage[index])) return Status::InvalidArgument;
      translated[index] = offset(damage[index]);
    }
    const bool wasOpen = frameOpen();
    const auto result = repaint ? panel_.beginRepaintFrame(translated, count)
                                : panel_.beginFrame(count ? translated : nullptr, count);
    if (result == Status::Ok && !wasOpen && frameOpen()) {
      damageCount_ = count;
      for (size_t index = 0; index < count; ++index) damage_[index] = damage[index];
    }
    return result;
  }

  static bool mapViewport(const NativeFramebuffer &native, NativeFramebuffer &frame) {
    if (!native.fencedAtomicMipiRmw || !native.pixels || native.stride < native.width ||
        native.width < Left + Width || native.height < Top + Height ||
        native.height > SIZE_MAX / native.stride / sizeof(uint16_t)) return false;
    const size_t rowBytes = native.stride * sizeof(uint16_t);
    const size_t offsetBytes = Top * rowBytes + Left * sizeof(uint16_t);
    const size_t spanBytes = Height * rowBytes;
    if (offsetBytes > native.bytes || spanBytes > native.bytes - offsetBytes ||
        rowBytes % CacheLineBytes) return false;
    auto *pixels = native.pixels + offsetBytes / sizeof(uint16_t);
    if (reinterpret_cast<uintptr_t>(pixels) % CacheLineBytes) return false;

    // The crop keeps the panel pitch. A full-pitch row sync remains inside
    // the fenced allocation, but generic fast paths cannot paint the panel.
    frame = {pixels, Width, Height, native.stride, spanBytes};
    frame.cpuWritebackAtCommit = native.cpuWritebackAtCommit;
    return true;
  }

  void closeMapping() {
    mapping_ = {};
    directMapping_ = false;
    damageCount_ = 0;
  }

  static bool inside(const DirtyRect &rect) {
    return rect.x >= 0 && rect.y >= 0 && rect.width > 0 && rect.height > 0 &&
        rect.width <= Width && rect.height <= Height &&
        rect.x <= Width - rect.width && rect.y <= Height - rect.height;
  }

  static DirtyRect offset(const DirtyRect &rect) {
    return {Left + rect.x, Top + rect.y, rect.width, rect.height};
  }

  static PixelView crop(PixelView frame) {
    if (!frame.valid() || frame.width < Left + Width || frame.height < Top + Height) return {nullptr, 0};
    return {frame.data + (size_t(Top) * frame.stride + Left) * sizeof(uint16_t),
        Width, Height, frame.stride, frame.order};
  }

  nice_gfx::Backend &panel_;
  uint16_t *viewport_ = nullptr;
  NativeFramebuffer mapping_{};
  DirtyRect damage_[MaxDamage]{};
  size_t damageCount_ = 0;
  bool directMapping_ = false;
  uint32_t directFrames_ = 0;
  uint32_t stagedFrames_ = 0;
  uint64_t uploadedPixels_ = 0;
};

} // namespace nice_gfx
