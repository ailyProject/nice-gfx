#pragma once

#include "../../../Display/Backend.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "RotatedRgb565Composition.h"

#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4)
#include <soc/soc_caps.h>
#if SOC_PPA_SUPPORTED && (!defined(CONFIG_IDF_TARGET_ESP32P4) || !NICE_GFX_P4_DISABLE_PPA)
#include <driver/ppa.h>
#include <esp_cache.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <esp_timer.h>
#if defined(CONFIG_IDF_TARGET_ESP32S31)
#include "../Memory/FlashEncryption.h"
#endif
#include "CachedPortraitRowWork.h"
#include "RotatedRgb565Pager.h"
#include "RotatedRgb565Slide.h"
#define NICE_GFX_S31_RGB_PORTRAIT_PPA 1
#endif
#endif

namespace nice_gfx {

// Keep the video controller at its native timing and rotate RGB565 output
// clockwise: physical (LogicalHeight - 1 - logicalY, logicalX).
// Call begin() after the physical display is ready. Mapped storage lives in
// logical axes and applies only to that open transaction's dirty regions.
template<uint16_t LogicalWidth, uint16_t LogicalHeight>
class Esp32S31RgbPortraitBackend final : public nice_gfx::Backend {
  using Status = nice_gfx::Status;
  using PixelView = nice_gfx::PixelView;
  using DirtyRect = nice_gfx::DirtyRect;

 public:
  static_assert(LogicalWidth > 0 && LogicalWidth <= 0x3fff && LogicalHeight > 0 && LogicalHeight <= 0x3fff,
                "Portrait dimensions must fit the RGB SRM picture fields");
  static constexpr uint16_t Width = LogicalWidth;
  static constexpr uint16_t Height = LogicalHeight;
  static constexpr uint8_t Rotation = 1;

  explicit Esp32S31RgbPortraitBackend(Backend &physical) : physical_(physical) {}
  ~Esp32S31RgbPortraitBackend() override { releaseStage(); }
  Esp32S31RgbPortraitBackend(const Esp32S31RgbPortraitBackend &) = delete;
  Esp32S31RgbPortraitBackend &operator=(const Esp32S31RgbPortraitBackend &) = delete;

  // The board display owns hardware startup. Call its begin() first, then
  // beginChecked() on the logical PortraitDisplay.
  Status begin() override {
    if (!physical_.ready()) return save(Status::NotInitialized);
    if (physical_.width() != Height || physical_.height() != Width || physical_.rotation() != 0) {
      return save(Status::InvalidArgument);
    }
    started_ = true;
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (!staging_ && physical_.supportsFrameBlit()) {
      auto *staging = static_cast<uint16_t *>(heap_caps_aligned_calloc(
          64, size_t(Width) * Height, sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (staging) {
        ppa_client_config_t client{};
        client.oper_type = PPA_OPERATION_SRM;
        client.max_pending_trans_num = 1;
        if (ppa_register_client(&client, &rotationClient_) == ESP_OK) staging_ = staging;
        else heap_caps_free(staging);
      }
    }
#endif
    return save(Status::Ok);
  }

  void end() override {
    physical_.end();
    releaseStage();
    started_ = false;
    window_ = {};
    cursor_ = 0;
    committed_ = 0;
    rotatedRegions_ = 0;
    rotationFallbacks_ = 0;
    rotationMicros_ = 0;
    composedPhysicalFrames_ = 0;
    composedPhysicalZoomFrames_ = composedPhysicalPagerFrames_ = composedPhysicalSlideFrames_ = 0;
    parallelZoomOperations_ = 0;
    parallelSlideOperations_ = 0;
    parallelVerticalScrollFrames_ = 0;
    ppaVerticalScrollFrames_ = 0;
    parallelBrightnessFrames_ = brightnessDimMicros_ = 0;
    physicalCompositionMicros_ = physicalZoomMicros_ = 0;
    save(Status::NotInitialized);
  }

  bool ready() const override { return started_ && physical_.ready(); }
  uint16_t width() const override { return Width; }
  uint16_t height() const override { return Height; }
  uint8_t rotation() const override { return Rotation; }
  Status setRotation(uint8_t rotation) override {
    return save(rotation == Rotation ? Status::Ok : Status::Unsupported);
  }
  Status status() const override { return status_; }
  bool refreshBusy() const override { return physical_.refreshBusy(); }
  bool frameOpen() const override { return physical_.frameOpen(); }
  // Scene capture consumers require the original colors for local thumbnails.
  PixelView presentedPixels() const override {
    return brightnessKeep_ == 255 && presentedKeep_ == 255 ? physical_.presentedPixels() : PixelView{nullptr, 0};
  }

  // Software attenuation for boards that cannot vary LCD backlight current.
  // Schedule a frame after a change. A partial repaint is sufficient when the
  // backend holds a complete undimmed scene in the logical staging buffer.
  bool setSoftwareBrightness(uint8_t percent) {
    const uint8_t keep = uint8_t((255u * std::min<uint8_t>(percent, 100) + 50u) / 100u);
    if (keep == brightnessKeep_) return false;
    brightnessKeep_ = keep;
    return true;
  }
  bool canReuseBrightnessScene() const {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    return stagingValid_ && !frameOpen();
#else
    return false;
#endif
  }
  uint32_t committedFrames() const { return committed_; }
  uint32_t rotatedRegions() const { return rotatedRegions_; }
  uint32_t rotationFallbacks() const { return rotationFallbacks_; }
  uint64_t rotationMicros() const { return rotationMicros_; }
  uint32_t composedPhysicalFrames() const { return composedPhysicalFrames_; }
  uint32_t composedPhysicalZoomFrames() const { return composedPhysicalZoomFrames_; }
  uint32_t composedPhysicalPagerFrames() const { return composedPhysicalPagerFrames_; }
  uint32_t composedPhysicalSlideFrames() const { return composedPhysicalSlideFrames_; }
  uint32_t parallelSlideOperations() const { return parallelSlideOperations_; }
  uint32_t parallelVerticalScrollFrames() const { return parallelVerticalScrollFrames_; }
  uint32_t ppaVerticalScrollFrames() const { return ppaVerticalScrollFrames_; }
  uint32_t parallelZoomOperations() const { return parallelZoomOperations_; }
  uint32_t parallelBrightnessFrames() const { return parallelBrightnessFrames_; }
  uint64_t brightnessDimMicros() const { return brightnessDimMicros_; }
  uint64_t physicalCompositionMicros() const { return physicalCompositionMicros_; }
  uint64_t physicalZoomMicros() const { return physicalZoomMicros_; }

  // The optional physical composition cache owns two additional full images.
  // Its pictures are rebuilt from the caller's immutable revision contracts.
  bool enableCachedComposition(bool enabled = true) {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (frameOpen()) return false;
    cachedCompositionEnabled_ = enabled;
    if (!cachedCompositionEnabled_ && !cachedZoomEnabled_ && !cachedSlideEnabled_) releaseCachedSources();
    return true;
#else
    return !enabled;
#endif
  }

  bool enableCachedZoom(bool enabled = true) {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (frameOpen()) return false;
    cachedZoomEnabled_ = enabled;
    if (!cachedCompositionEnabled_ && !cachedZoomEnabled_ && !cachedSlideEnabled_) releaseCachedSources();
    return true;
#else
    return !enabled;
#endif
  }


  bool enableCachedPager(bool enabled = true) {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (frameOpen()) return false;
    cachedPagerEnabled_ = enabled;
    if (!enabled) releasePagerPanes();
    return true;
#else
    return !enabled;
#endif
  }

  bool enableCachedSlide(bool enabled = true) {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (frameOpen()) return false;
    cachedSlideEnabled_ = enabled;
    if (!cachedCompositionEnabled_ && !cachedZoomEnabled_ && !cachedSlideEnabled_) releaseCachedSources();
    return true;
#else
    return !enabled;
#endif
  }

  bool supportsCachedSlideComposition() const override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    return cachedSlideEnabled_ && rotationClient_;
#else
    return false;
#endif
  }

  bool supportsCachedDeckComposition() const override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    return ready() && rotationClient_;
#else
    return false;
#endif
  }

  bool supportsCachedPagerComposition() const override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    return cachedPagerEnabled_ && rotationClient_;
#else
    return false;
#endif
  }

  Status poll(uint32_t now) override { return save(physical_.poll(now)); }
  Status beginWrite() override { return save(physical_.beginWrite()); }
  Status finish() override { return save(physical_.finish()); }

  Status beginFrame(const DirtyRect *rects, size_t count) override {
    return beginPortraitFrame(rects, count, false);
  }

  Status beginRepaintFrame(const DirtyRect *rects, size_t count) override {
#if defined(CONFIG_IDF_TARGET_ESP32P4) && NICE_GFX_FRAME_REPAINT_INHERIT
    return beginPortraitFrame(rects, count, true);
#else
    (void)rects; (void)count;
    return Status::Unsupported;
#endif
  }

 private:
  Status beginPortraitFrame(const DirtyRect *rects, size_t count, bool repaint) {
    if (!ready()) return save(Status::NotInitialized);
    if ((!rects && count) || count > MaxDamage) return save(Status::InvalidArgument);
    DirtyRect damage[MaxDamage];
    for (size_t index = 0; index < count; ++index) {
      if (!inside(rects[index])) return save(Status::InvalidArgument);
      damage[index] = toPhysical(rects[index]);
    }
    const bool wasOpen = physical_.frameOpen();
    size_t physicalCount = count;
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    const bool wholeFrame = count == 1 && rects[0].pixels() == size_t(Width) * Height;
    // The renderer sees its original logical damage. Inheritance sees a
    // complete physical replacement because a new level applies everywhere.
    const bool recolorStage = !wasOpen && count && !wholeFrame && stagingValid_ && brightnessKeep_ != presentedKeep_;
    if (recolorStage) {
      damage[0] = {0, 0, Height, Width};
      physicalCount = 1;
    }
#endif
    const auto *physicalDamage = physicalCount ? damage : nullptr;
    const Status result = repaint ? physical_.beginRepaintFrame(physicalDamage, physicalCount) :
                                    physical_.beginFrame(physicalDamage, physicalCount);
    if (result == Status::Ok && !wasOpen && physical_.frameOpen()) {
      frameKeep_ = brightnessKeep_;
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
      staged_ = staging_ && count && (stagingValid_ || wholeFrame);
      recoloringStage_ = recolorStage;
      fullCompositionFrame_ = wholeFrame;
      logicalTargetTouched_ = physicalTargetTouched_ = false;
      physicalBrightnessApplied_ = false;
      physicalCompositionStatus_ = Status::Ok;
      damageCount_ = physicalCount;
      if (recolorStage) damage_[0] = {0, 0, Width, Height};
      else for (size_t index = 0; index < count; ++index) damage_[index] = rects[index];
#endif
    }
    return save(result);
  }

 public:
  Status commitFrame() override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (physicalTargetTouched_) {
      if (physicalCompositionStatus_ == Status::Ok && frameKeep_ != 255 && !physicalBrightnessApplied_) {
        NativeFramebuffer output{};
        physicalCompositionStatus_ = mapPhysicalTarget(output);
        if (physicalCompositionStatus_ == Status::Ok) physicalCompositionStatus_ = dimPhysicalDamage(output);
        physicalBrightnessApplied_ = true;
      }
      if (physicalCompositionStatus_ != Status::Ok) {
        const Status failed = physicalCompositionStatus_;
        abortFrame();
        return save(failed);
      }
      const Status result = physical_.commitFrame();
      if (result == Status::Ok || !physical_.frameOpen()) physicalTargetTouched_ = false;
      if (result == Status::Ok) {
        presentedKeep_ = frameKeep_;
        ++committed_;
        if (physicalPagerFrame_) ++composedPhysicalPagerFrames_;
        else if (physicalSlideFrame_) ++composedPhysicalSlideFrames_;
        else if (physicalZoomFrame_) ++composedPhysicalZoomFrames_;
        else ++composedPhysicalFrames_;
      }
      return save(result);
    }
    if (staged_) {
      const Status presented = presentStage();
      staged_ = false;
      damageCount_ = 0;
      if (presented != Status::Ok) {
        stagingValid_ = false;
        physical_.abortFrame();
        return save(presented);
      }
      const Status result = physical_.commitFrame();
      stagingValid_ = result == Status::Ok;
      if (result == Status::Ok) {
        presentedKeep_ = frameKeep_;
        ++committed_;
      }
      return save(result);
    }
#endif
    const Status result = physical_.commitFrame();
    if (result == Status::Ok) {
      presentedKeep_ = frameKeep_;
      ++committed_;
    }
    return save(result);
  }

  Status abortFrame() override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (staged_) stagingValid_ = false;
    staged_ = false;
    physicalTargetTouched_ = false;
    damageCount_ = 0;
#endif
    return save(physical_.abortFrame());
  }

  bool supportsFrameBlit() const override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    return staging_ != nullptr;
#else
    return false;
#endif
  }

  bool canFrameBlit(PixelView view) const override {
    return supportsFrameBlit() && view.valid() && view.width <= Width && view.height <= Height;
  }

  Status mapNativeFramebuffer(nice_gfx::NativeFramebuffer &frame) override {
    frame = {};
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (staged_) {
      logicalTargetTouched_ = true;
      frame = {staging_, Width, Height, Width, size_t(Width) * Height * sizeof(uint16_t)};
      return Status::Ok;
    }
#endif
    return Status::Unsupported;
  }

  Status cacheFrameSource(const FrameSource &source) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if ((!cachedCompositionEnabled_ && !cachedZoomEnabled_ && !cachedSlideEnabled_) || !rotationClient_ || frameOpen() || !validSource(source))
      return Status::Unsupported;
    return resolveCachedSource(source, nullptr, false) ? Status::Ok : Status::Unsupported;
#else
    (void)source;
    return Status::Unsupported;
#endif
  }

  Status composeOpaqueFrame(const OpaqueFrameComposition &composition) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    const auto &area = composition.foregroundArea;
    if (!cachedCompositionEnabled_ || !damageCount_ || !frameOpen() ||
        logicalTargetTouched_ || physicalTargetTouched_ || !inside(area) ||
        !inside({composition.sourceX, composition.sourceY, area.width, area.height}) ||
        !validSource(composition.background) || !validSource(composition.foreground)) return Status::Unsupported;
    if (overlaps(composition.background.pixels.data, viewBytes(composition.background),
                 composition.foreground.pixels.data, viewBytes(composition.foreground))) return Status::Unsupported;

    NativeFramebuffer output;
    const Status mapped = mapPhysicalTarget(output);
    if (mapped != Status::Ok) return mapped;
    const size_t outputBytes = mappedFrameBytes(output);
    if (overlaps(output.pixels, outputBytes, composition.background.pixels.data, viewBytes(composition.background)) ||
        overlaps(output.pixels, outputBytes, composition.foreground.pixels.data, viewBytes(composition.foreground)))
      return Status::Unsupported;

    const auto *readyForeground = findRotatedSource(composition.foreground);
    const auto *background = resolveCachedSource(composition.background, readyForeground, true);
    if (!background) return Status::Unsupported;
    const auto *foreground = resolveCachedSource(composition.foreground, background, true);
    if (!foreground) return Status::Unsupported;

    startPhysicalWrite(false);
    const auto rotatedArea = toPhysical(area);
    const auto rotatedSource = toPhysical({composition.sourceX, composition.sourceY, area.width, area.height});
    const int64_t started = esp_timer_get_time();
    const auto composeDamage = [&](const DirtyRect *regions, size_t count, const auto &dim) {
      for (size_t index = 0; index < count; ++index) {
        platform::detail::composeRotatedRgb565Damage(output.pixels, background->pixels, foreground->pixels, Height,
            toPhysical(regions[index]), rotatedArea, size_t(rotatedSource.x), size_t(rotatedSource.y),
            dim, output.stride);
      }
    };
#if defined(CONFIG_IDF_TARGET_ESP32P4) && NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
    namespace rows = platform::detail;
    const auto composeParallel = [&](const auto &dim) {
      return rows::tryDrawPhysicalRows(output.pixels, output.stride, damage_, damageCount_,
          [&](const rows::PhysicalRowDamage &work, bool worker) {
            composeDamage(work.damage, work.count, dim);
            if (!worker && output.cpuWritebackAtCommit && frameKeep_ == 255) return Status::Ok;
            return rows::syncPhysicalRowDamage(output.pixels + size_t(work.firstRow) * output.stride,
                size_t(work.lastRow - work.firstRow) * output.stride * sizeof(uint16_t));
          });
    };
    Status parallel;
#if !defined(NICE_GFX_P4_MODAL_DIM_LUT) || NICE_GFX_P4_MODAL_DIM_LUT
    if (output.cpuWritebackAtCommit && composition.backgroundKeep && composition.backgroundKeep != 255) {
      // Both painters borrow the owner's exact lookup until the worker joins.
      const rows::Rgb565DimLut dim(composition.backgroundKeep);
      parallel = composeParallel(&dim);
    } else
#endif
    {
      parallel = composeParallel(composition.backgroundKeep);
    }
    if (parallel != Status::Unsupported) {
      physicalCompositionMicros_ += uint64_t(esp_timer_get_time() - started);
      physicalCompositionStatus_ = parallel;
      return save(parallel);
    }
#endif
    int32_t firstRow = 0, lastRow = Width;
    if (fullCompositionFrame_ && output.stride == Height) {
      platform::detail::composeRotatedRgb565(output.pixels, background->pixels, foreground->pixels, Height, Width,
          rotatedArea, size_t(rotatedSource.x), size_t(rotatedSource.y), composition.backgroundKeep);
    } else {
      firstRow = Width; lastRow = 0;
      for (size_t index = 0; index < damageCount_; ++index) {
        const auto &damage = damage_[index];
        firstRow = std::min(firstRow, damage.x);
        lastRow = std::max(lastRow, damage.x + damage.width);
      }
      composeDamage(damage_, damageCount_, composition.backgroundKeep);
    }
    const auto result = syncPhysicalRows(output, firstRow, lastRow);
    physicalCompositionMicros_ += uint64_t(esp_timer_get_time() - started);
    return result;
#else
    (void)composition;
    return Status::Unsupported;
#endif
  }

  Status composeCachedZoomWindow(const FrameSource &source, const DirtyRect &viewport, const DirtyRect &window) override {
    return composeCachedZoomWindow(source, viewport, window, FrameSource{});
  }

  Status composeCachedZoomWindow(const FrameSource &source, const DirtyRect &viewport, const DirtyRect &window,
                                 const FrameSource &backdrop) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    const bool restoreBackdrop = backdrop.pixels.data != nullptr;
    if (!cachedZoomEnabled_ || !rotationClient_ || !damageCount_ || !frameOpen() ||
        logicalTargetTouched_ || physicalTargetTouched_ || !inside(viewport) || !inside(window) ||
        !contains(viewport, window) || !validSource(source) || (restoreBackdrop && !validSource(backdrop)))
      return Status::Unsupported;
    int32_t firstRow = Width, lastRow = 0;
    for (size_t index = 0; index < damageCount_; ++index) {
      const auto &area = damage_[index];
      if (!contains(restoreBackdrop ? viewport : window, area)) return Status::Unsupported;
      firstRow = std::min(firstRow, area.x);
      lastRow = std::max(lastRow, area.x + area.width);
    }
    NativeFramebuffer output;
    const auto mapped = mapPhysicalTarget(output);
    if (mapped != Status::Ok) return mapped;
    const size_t outputBytes = mappedFrameBytes(output);
    if (overlaps(output.pixels, outputBytes, source.pixels.data, viewBytes(source)) ||
        (restoreBackdrop && overlaps(output.pixels, outputBytes, backdrop.pixels.data, viewBytes(backdrop))))
      return Status::Unsupported;
    const RotatedSource *cachedBackdrop = restoreBackdrop ? findRotatedSource(backdrop) : nullptr;
    const auto *cached = resolveCachedSource(source, cachedBackdrop, true);
    if (!cached) return Status::Unsupported;
    if (restoreBackdrop && !cachedBackdrop) cachedBackdrop = resolveCachedSource(backdrop, cached, true);
    if (restoreBackdrop && !cachedBackdrop) return Status::Unsupported;
    const auto *backgroundPixels = cachedBackdrop ? cachedBackdrop->pixels : nullptr;

    startPhysicalWrite(true);
    const int64_t started = esp_timer_get_time();
    const auto parallel = platform::detail::tryComposeCachedZoomParallel<Height>(
        output.pixels, cached->pixels, viewport, window, damage_, damageCount_, zoomColumns_,
        backgroundPixels, output.stride, output.cpuWritebackAtCommit && frameKeep_ == 255);
    if (parallel != Status::Unsupported) {
      physicalZoomMicros_ += uint64_t(esp_timer_get_time() - started);
      physicalCompositionStatus_ = parallel;
      if (parallel == Status::Ok) ++parallelZoomOperations_;
      return save(parallel);
    }
    platform::detail::composeRotatedZoomRgb565(output.pixels, cached->pixels, Height, viewport, window,
                                              damage_, damageCount_, zoomColumns_, backgroundPixels, output.stride);
    const auto result = syncPhysicalRows(output, firstRow, lastRow);
    physicalZoomMicros_ += uint64_t(esp_timer_get_time() - started);
    return result;
#else
    (void)source;
    (void)viewport;
    (void)window;
    (void)backdrop;
    return Status::Unsupported;
#endif
  }


  Status composeCachedSlideFrame(const CachedSlideComposition &composition) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (!supportsCachedSlideComposition() || !damageCount_ || !frameOpen() ||
        logicalTargetTouched_ || physicalTargetTouched_ || !composition.slices ||
        !composition.count || composition.count > 6) return Status::Unsupported;
    bool needed[2]{};
    uint64_t covered = 0;
    for (size_t index = 0; index < composition.count; ++index) {
      const auto &slice = composition.slices[index];
      const auto &area = slice.area;
      if (slice.source > 1 || !inside(area) ||
          !inside({slice.sourceX, slice.sourceY, area.width, area.height})) return Status::Unsupported;
      for (size_t prior = 0; prior < index; ++prior) {
        const auto &other = composition.slices[prior].area;
        if (area.x < other.x + other.width && other.x < area.x + area.width &&
            area.y < other.y + other.height && other.y < area.y + area.height) return Status::Unsupported;
      }
      needed[slice.source] = true;
      covered += area.pixels();
    }
    if (covered != size_t(Width) * Height) return Status::Unsupported;
    for (uint8_t source = 0; source < 2; ++source)
      if (needed[source] && !validSource(composition.sources[source])) return Status::Unsupported;

    NativeFramebuffer output;
    const auto mapped = mapPhysicalTarget(output);
    if (mapped != Status::Ok) return mapped;
    const size_t outputBytes = mappedFrameBytes(output);
    for (uint8_t source = 0; source < 2; ++source) {
      const auto &pic = composition.sources[source];
      if (needed[source] && overlaps(output.pixels, outputBytes, pic.pixels.data, viewBytes(pic))) return Status::Unsupported;
    }

    const RotatedSource *cached[2]{};
    if (needed[1]) cached[1] = findRotatedSource(composition.sources[1]);
    if (needed[0]) cached[0] = resolveCachedSource(composition.sources[0], cached[1], true);
    if (needed[0] && !cached[0]) return Status::Unsupported;
    if (needed[1] && !cached[1]) cached[1] = resolveCachedSource(composition.sources[1], cached[0], true);
    if (needed[1] && !cached[1]) return Status::Unsupported;
    const uint16_t *sources[2]{};
    for (uint8_t source = 0; source < 2; ++source) {
      if (!cached[source]) continue;
      sources[source] = cached[source]->pixels;
      if (overlaps(output.pixels, outputBytes, sources[source], RotatedAllocationBytes)) return Status::Unsupported;
    }

    int32_t firstRow = Width, lastRow = 0;
    for (size_t index = 0; index < damageCount_; ++index) {
      firstRow = std::min(firstRow, damage_[index].x);
      lastRow = std::max(lastRow, damage_[index].x + damage_[index].width);
    }
    startPhysicalWrite(false);
    physicalSlideFrame_ = true;
    const auto parallel = platform::detail::tryComposeCachedSlideParallel(
        output.pixels, Height, sources, composition.slices, composition.count, damage_, damageCount_,
        output.stride, output.cpuWritebackAtCommit && frameKeep_ == 255);
    if (parallel != Status::Unsupported) {
      physicalCompositionStatus_ = parallel;
      if (parallel == Status::Ok) ++parallelSlideOperations_;
      return save(parallel);
    }
    platform::detail::composeRotatedSlide565(output.pixels, Height, sources, composition.slices,
                                              composition.count, damage_, damageCount_, output.stride);
    return syncPhysicalRows(output, firstRow, lastRow);
#else
    (void)composition;
    return Status::Unsupported;
#endif
  }

  bool rotateRgb565Clockwise(PixelView input, const NativeFramebuffer &output) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (!rotationClient_ || !validDeckImage(input) || !output.pixels ||
        output.width != input.height || output.height != input.width ||
        output.stride < output.width || output.stride >= 0x4000 ||
        (output.stride & 31u) || (reinterpret_cast<uintptr_t>(output.pixels) & 63u)) return false;
    const size_t bytes = output.stride * output.height * sizeof(uint16_t);
    if (output.bytes < bytes || !validRam(output.pixels, bytes) ||
        overlaps(output.pixels, bytes, input.data, deckImageBytes(input))) return false;
    ppa_srm_oper_config_t op{};
    op.in.buffer = input.data;
    op.in.pic_w = input.stride;
    op.in.pic_h = op.in.block_h = input.height;
    op.in.block_w = input.width;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = output.pixels;
    op.out.buffer_size = bytes;
    op.out.pic_w = output.stride;
    op.out.pic_h = output.height;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.rotation_angle = PPA_SRM_ROTATION_ANGLE_270;
    op.scale_x = op.scale_y = 1.0f;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    return ppa_do_scale_rotate_mirror(rotationClient_, &op) == ESP_OK &&
      esp_cache_msync(output.pixels, bytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C) == ESP_OK;
#else
    (void)input; (void)output;
    return false;
#endif
  }

  Status composeCachedDeckFrame(const CachedDeckComposition &composition) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    const auto &area = composition.area;
    const auto &background = composition.background;
    if (!supportsCachedDeckComposition() || !damageCount_ || !frameOpen() ||
        logicalTargetTouched_ || physicalTargetTouched_ || !inside(area) ||
        composition.count > 4 || (composition.count && !composition.layers) ||
        background.width != size_t(area.height) || background.height != size_t(area.width) ||
        !validDeckImage(background)) return Status::Unsupported;
    for (size_t i = 0; i < composition.count; ++i) {
      const auto &layer = composition.layers[i];
      const auto &pixels = layer.pixels;
      if (layer.area.width <= 0 || layer.area.width > 0x3fff || layer.area.height <= 0 || layer.area.height > 0x3fff ||
          layer.clip.width < 0 || layer.clip.height < 0 || !validDeckImage(pixels) ||
          (layer.alpha && !validRam(layer.alpha, pixels.width * pixels.height, false))) return Status::Unsupported;
      if (layer.alphaCorner && (!layer.alpha || size_t(layer.alphaCorner) * 2 > std::min(pixels.width, pixels.height)))
        return Status::Unsupported;
      if (layer.sourceContent.width || layer.sourceContent.height || layer.targetContent.width || layer.targetContent.height) {
        if (!validDeckContent(layer.sourceContent, int32_t(pixels.height), int32_t(pixels.width)) ||
            !validDeckContent(layer.targetContent, layer.area.width, layer.area.height)) return Status::Unsupported;
      }
    }

    int32_t firstRow = Width, lastRow = 0;
    for (size_t i = 0; i < damageCount_; ++i) {
      const auto &dirty = damage_[i];
      if (!contains(area, dirty)) return Status::Unsupported;
      firstRow = std::min(firstRow, dirty.x);
      lastRow = std::max(lastRow, dirty.x + dirty.width);
    }
    NativeFramebuffer output;
    const auto mapped = mapPhysicalTarget(output);
    if (mapped != Status::Ok) return mapped;
    const size_t outputBytes = mappedFrameBytes(output);
    if (overlaps(output.pixels, outputBytes, &composition, sizeof(composition)) ||
        (composition.count && overlaps(output.pixels, outputBytes, composition.layers, composition.count * sizeof(CachedDeckLayer))) ||
        overlaps(output.pixels, outputBytes, background.data, deckImageBytes(background))) return Status::Unsupported;
    for (size_t i = 0; i < composition.count; ++i) {
      const auto &layer = composition.layers[i];
      const auto &pixels = layer.pixels;
      if (overlaps(output.pixels, outputBytes, pixels.data, deckImageBytes(pixels)) ||
          overlaps(output.pixels, outputBytes, layer.alpha, pixels.width * pixels.height)) return Status::Unsupported;
    }

    startPhysicalWrite(false);
    const auto started = esp_timer_get_time();
    // Reuse the owner's zoom-column scratch. The open frame selects one writer.
    const auto parallel = platform::detail::tryComposeCachedDeckParallel<Height>(
        output.pixels, composition, damage_, damageCount_, zoomColumns_, output.stride,
        output.cpuWritebackAtCommit && frameKeep_ == 255);
    if (parallel != Status::Unsupported) {
      physicalCompositionMicros_ += uint64_t(esp_timer_get_time() - started);
      physicalCompositionStatus_ = parallel;
      return save(parallel);
    }
    platform::detail::composeRotatedDeck565(output.pixels, Height, composition, damage_, damageCount_, zoomColumns_, output.stride);
    const auto result = syncPhysicalRows(output, firstRow, lastRow);
    physicalCompositionMicros_ += uint64_t(esp_timer_get_time() - started);
    return result;
#else
    (void)composition;
    return Status::Unsupported;
#endif
  }

  Status cachePagerPane(const FrameSource &source, const DirtyRect &band) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (!supportsCachedPagerComposition() || frameOpen() || !validPagerPane(source, band))
      return Status::Unsupported;
    if (lookupPagerPane(source, band)) return Status::Ok;
    RotatedPagerPane *slot = &pagerPanes_[0];
    for (auto &pane : pagerPanes_) {
      if (pane.source == source.pixels.data) { slot = &pane; break; }
      if (!pane.source || (slot->source && pane.used < slot->used)) slot = &pane;
    }
    const size_t pitch = (size_t(band.height) + 31u) & ~size_t(31u);
    const size_t bytes = pitch * size_t(band.width) * sizeof(uint16_t);
    if (slot->bytes < bytes) {
      auto *next = static_cast<uint16_t *>(heap_caps_aligned_calloc(
          64, bytes / sizeof(uint16_t), sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (!next) return Status::Unsupported;
      if (slot->pixels) heap_caps_free(slot->pixels);
      slot->pixels = next;
      slot->bytes = bytes;
    }
    slot->source = nullptr;
    // Rotate once while idle. Unusual pitches/crops that the PPA rejects
    // still have an exact portable transpose into the independent atlas.
    bool ready = false;
    if (pitch < 0x4000) {
      const auto &image = source.pixels;
      ppa_srm_oper_config_t op{};
      op.in.buffer = image.data;
      op.in.pic_w = image.stride;
      op.in.pic_h = image.height;
      op.in.block_w = band.width;
      op.in.block_h = band.height;
      op.in.block_offset_y = band.y;
      op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
      op.out.buffer = slot->pixels;
      op.out.buffer_size = slot->bytes;
      op.out.pic_w = pitch;
      op.out.pic_h = band.width;
      op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
      op.rotation_angle = PPA_SRM_ROTATION_ANGLE_270;
      op.byte_swap = image.order == PixelOrder::Wire;
      op.scale_x = op.scale_y = 1.0f;
      op.mode = PPA_TRANS_MODE_BLOCKING;
      const auto result = ppa_do_scale_rotate_mirror(rotationClient_, &op);
      if (result == ESP_OK) {
        if (esp_cache_msync(slot->pixels, bytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C) != ESP_OK) return Status::IoError;
        ready = true;
      } else if (result != ESP_ERR_INVALID_ARG && result != ESP_ERR_NOT_SUPPORTED) {
        return Status::IoError;
      }
    }
    if (!ready) platform::detail::rotatePagerPaneRgb565(slot->pixels, pitch, source.pixels, band);
    slot->source = source.pixels.data;
    slot->owner = source.owner;
    slot->revision = source.revision;
    slot->inputStride = source.pixels.stride;
    slot->inputHeight = source.pixels.height;
    slot->order = source.pixels.order;
    slot->band = band;
    slot->pitch = pitch;
    slot->used = ++pagerSourceClock_;
    return Status::Ok;
#else
    (void)source;
    (void)band;
    return Status::Unsupported;
#endif
  }

  Status composeCachedPagerFrame(const FrameSource *panes, size_t count, const DirtyRect &viewport,
                                 const DirtyRect &band, int32_t scrollX) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (!supportsCachedPagerComposition() || !damageCount_ || !frameOpen() || !panes ||
        count < 2 || count > MaxPagerPanes || scrollX < 0 || logicalTargetTouched_ ||
        physicalTargetTouched_ || !inside(viewport) || !inside(band) || !contains(viewport, band) ||
        band.x != viewport.x || band.width != viewport.width ||
        size_t(scrollX) > (count - 1) * size_t(viewport.width)) return Status::Unsupported;
    bool needed[MaxPagerPanes]{};
    int32_t firstRow = Width, lastRow = 0;
    for (size_t i=0; i<damageCount_; ++i) {
      const auto &area = damage_[i];
      if (!contains(band, area)) return Status::Unsupported;
      const size_t first = size_t(scrollX + area.x - band.x);
      const size_t last = first + size_t(area.width) - 1;
      needed[first / size_t(band.width)] = needed[last / size_t(band.width)] = true;
      firstRow = std::min(firstRow, area.x);
      lastRow = std::max(lastRow, area.x + area.width);
    }
    const DirtyRect localBand(0, band.y-viewport.y, band.width, band.height);
    RotatedPagerPane *lease[MaxPagerPanes]{};
    const uint16_t *sources[MaxPagerPanes]{};
    size_t pitch = 0;
    for (size_t i=0; i<count; ++i) {
      if (!needed[i]) continue;
      if (panes[i].pixels.height != size_t(viewport.height) || !validPagerPane(panes[i], localBand))
        return Status::Unsupported;
      lease[i] = lookupPagerPane(panes[i], localBand);
      if (!lease[i] || (pitch && lease[i]->pitch != pitch)) return Status::Unsupported;
      pitch = lease[i]->pitch;
      sources[i] = lease[i]->pixels;
    }
    NativeFramebuffer output;
    const auto mapped = mapPhysicalTarget(output);
    if (mapped != Status::Ok) return mapped;
    const size_t outputBytes = mappedFrameBytes(output);
    for (size_t i=0; i<count; ++i) if (lease[i]) {
      if (overlaps(output.pixels, outputBytes, lease[i]->pixels, lease[i]->bytes) ||
          overlaps(output.pixels, outputBytes, panes[i].pixels.data, pagerPaneBytes(panes[i])))
        return Status::Unsupported;
      lease[i]->used = ++pagerSourceClock_;
    }
    startPhysicalWrite(false);
    physicalPagerFrame_ = true;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    const auto parallel = platform::detail::tryComposeCachedPagerParallel(
        output.pixels, Height, sources, pitch, band, scrollX, damage_, damageCount_, output.stride,
        output.cpuWritebackAtCommit && frameKeep_ == 255);
    if (parallel != Status::Unsupported) {
      physicalCompositionStatus_ = parallel;
      return save(parallel);
    }
#endif
    platform::detail::composeRotatedPagerRgb565(output.pixels, Height, sources, pitch, band, scrollX,
                                                damage_, damageCount_, output.stride);
    return syncPhysicalRows(output, firstRow, lastRow);
#else
    (void)panes;
    (void)count;
    (void)viewport;
    (void)band;
    (void)scrollX;
    return Status::Unsupported;
#endif
  }

  bool supportsVerticalScrollComposition() const override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    return ready();
#else
    return false;
#endif
  }

  Status composeVerticalScrollFrame(const VerticalScrollComposition &scroll) override {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    const DirtyRect &area = scroll.viewport;
    if (scroll.fixedRight || scroll.repair.width || damageCount_ != 1 || !frameOpen() || logicalTargetTouched_ || physicalTargetTouched_ ||
        !inside(area) || !contains(area, damage_[0]) || !contains(damage_[0], area) ||
        !scroll.deltaY || scroll.deltaY <= -area.height || scroll.deltaY >= area.height ||
        frameKeep_ != presentedKeep_ || !scroll.renderStrip || !scroll.scratch ||
        scroll.scratchPixels < size_t(area.width)) return Status::Unsupported;
    const PixelView previous = physical_.previousAtomicRgbPixels();
    if (!previous.valid() || previous.width != Height || previous.height != Width) return Status::Unsupported;
    NativeFramebuffer output;
    const Status mapped = mapPhysicalTarget(output);
    if (mapped != Status::Ok) return mapped;
    const size_t previousBytes = ((previous.height - 1) * previous.stride + previous.width) * sizeof(uint16_t);
    if (overlaps(previous.data, previousBytes, output.pixels, mappedFrameBytes(output))) return Status::Unsupported;

    const int32_t shift = scroll.deltaY;
    const int32_t exposed = shift < 0 ? -shift : shift;
    const int32_t first = Height - area.y - area.height;
    const int32_t from = first + std::max<int32_t>(0, -shift);
    const int32_t to = first + std::max<int32_t>(0, shift);
    const size_t bytes = size_t(area.height - exposed) * sizeof(uint16_t);
    const auto *source = reinterpret_cast<const uint16_t *>(previous.data);
    const size_t tileRows = std::min(TileRows, scroll.scratchPixels / size_t(area.width));
    const int32_t top = shift > 0 ? area.y + area.height - exposed : area.y;
    const int32_t lastRow = area.x + area.width;
    const auto copyOverlap = [&](int32_t begin, int32_t end) {
      for (int32_t row = begin; row < end; ++row) {
        std::memcpy(output.pixels + size_t(row) * output.stride + to,
                    source + size_t(row) * previous.stride + from, bytes);
      }
    };
    const auto paintStrip = [&](int32_t y, size_t rows) {
      const DirtyRect strip(area.x, y, area.width, int32_t(rows));
      const auto painted = scroll.renderStrip(scroll.context, strip, scroll.scratch, area.width);
      if (painted != Status::Ok) return painted == Status::Unsupported ? Status::IoError : painted;
      transpose<false>(PixelView(scroll.scratch, area.width, rows, area.width, PixelOrder::Native), 0, rows);
      return Status::Ok;
    };
    const auto copyStrip = [&](int32_t begin, int32_t end, int32_t y, size_t rows) {
      const int32_t left = Height - y - int32_t(rows);
      for (int32_t row = begin; row < end; ++row) {
        auto *dest = output.pixels + size_t(row) * output.stride + left;
        const auto *pixels = tile_ + size_t(row - area.x) * rows;
        platform::detail::copyDimRotatedRgb565(dest, pixels, rows, frameKeep_);
      }
    };

    const bool singleStrip = size_t(exposed) <= tileRows;
    startPhysicalWrite(false);
    const DirtyRect overlap(to, area.x, area.height - exposed, area.width);
    bool hardwareCopy = false;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    if (singleStrip && output.cpuWritebackAtCommit) {
      auto work = [&]() { return paintStrip(top, exposed); };
      const auto status = physical_.copyPreviousAtomicRgbWhile(overlap, from, area.x,
          +[](void *context) { return (*static_cast<decltype(work) *>(context))(); }, &work);
      if (status != Status::Unsupported && status != Status::Ok) return status;
      hardwareCopy = status == Status::Ok;
    }
#endif
    if (!hardwareCopy && singleStrip) {
      const auto painted = paintStrip(top, exposed);
      if (painted != Status::Ok) return painted;
    }
    // A longer reveal takes multiple small raster tiles, but it still has
    // a single identical overlap. Keep that copy on PPA when possible.
    if (!hardwareCopy) hardwareCopy = physical_.copyPreviousAtomicRgb(overlap, from, area.x);
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
    if (!hardwareCopy && singleStrip) {
      // Both writers finish and flush disjoint complete rows. The reusable
      // strip is immutable until the worker releases it.
      namespace rows = platform::detail;
      const auto parallel = rows::tryDrawPhysicalRows(output.pixels, output.stride, &area, 1,
          [&](const rows::PhysicalRowDamage &part, bool worker) {
            copyOverlap(part.firstRow, part.lastRow);
            copyStrip(part.firstRow, part.lastRow, top, exposed);
            if (!worker && output.cpuWritebackAtCommit) return Status::Ok;
            auto *first = output.pixels + size_t(part.firstRow) * output.stride;
            const auto span = size_t(part.lastRow - part.firstRow) * output.stride * sizeof(uint16_t);
            return rows::syncPhysicalRowDamage(first, span);
          });
      if (parallel != Status::Unsupported) {
        if (parallel == Status::Ok) ++parallelVerticalScrollFrames_;
        physicalBrightnessApplied_ = true;
        physicalCompositionStatus_ = parallel;
        return save(parallel);
      }
    }
#endif
    if (!hardwareCopy) copyOverlap(area.x, lastRow);
    if (singleStrip) {
      copyStrip(area.x, lastRow, top, exposed);
    } else {
      for (int32_t y = top; y < top + exposed;) {
        const size_t rows = std::min(tileRows, size_t(top + exposed - y));
        const auto painted = paintStrip(y, rows);
        if (painted != Status::Ok) return painted;
        copyStrip(area.x, lastRow, y, rows);
        y += int32_t(rows);
      }
    }
    // The overlap is already dimmed to this level. Apply it only to new ink.
    physicalBrightnessApplied_ = true;
    const auto status = syncPhysicalRows(output, area.x, lastRow);
    if (status == Status::Ok && hardwareCopy) ++ppaVerticalScrollFrames_;
    return status;
#else
    (void)scroll;
    return Status::Unsupported;
#endif
  }

  // Present an opaque live source into a logical portrait rectangle. The
  // caller owns the RGB565 source through the blocking PPA transaction and
  // certifies that the view has already painted the rectangle's surroundings.
  Status presentUpsideDownRgb565Preview(PixelView source, const DirtyRect &crop, const DirtyRect &area) {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (!ready() || !rotationClient_ || !source.valid() || !inside(area) || frameOpen() ||
        brightnessKeep_ != 255 || presentedKeep_ != 255 || crop.x < 0 || crop.y < 0 ||
        crop.width <= 0 || crop.height <= 0 || size_t(crop.x + crop.width) > source.width ||
        size_t(crop.y + crop.height) > source.height || area.width != crop.width * 2 ||
        area.height != crop.height * 2) return Status::Unsupported;
    const auto begun = beginFrame(&area, 1);
    if (begun != Status::Ok) return begun;
    NativeFramebuffer frame{};
    const auto mapped = mapPhysicalTarget(frame);
    if (mapped != Status::Ok) { abortFrame(); return mapped; }
    const auto region = toPhysical(area);
    auto *rows = frame.pixels + size_t(region.y) * frame.stride;
    const size_t bytes = size_t(region.height) * frame.stride * sizeof(uint16_t);
    if (esp_cache_msync(rows, bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M) != ESP_OK) {
      abortFrame();
      return Status::IoError;
    }
    ppa_srm_oper_config_t op{};
    op.in.buffer = source.data;
    op.in.pic_w = source.stride;
    op.in.pic_h = source.height;
    op.in.block_offset_x = crop.x;
    op.in.block_offset_y = crop.y;
    op.in.block_w = crop.width;
    op.in.block_h = crop.height;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = frame.pixels;
    op.out.buffer_size = frame.bytes;
    op.out.pic_w = frame.stride;
    op.out.pic_h = frame.height;
    op.out.block_offset_x = region.x;
    op.out.block_offset_y = region.y;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    // 180 degrees of sensor installation plus the logical-to-LCD rotation.
    op.rotation_angle = PPA_SRM_ROTATION_ANGLE_90;
    op.scale_x = op.scale_y = 2.0f;
    op.byte_swap = source.order == PixelOrder::Wire;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    const auto started = esp_timer_get_time();
    if (ppa_do_scale_rotate_mirror(rotationClient_, &op) != ESP_OK ||
        esp_cache_msync(rows, bytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C) != ESP_OK) {
      abortFrame();
      return Status::Unsupported;
    }
    ++rotatedRegions_;
    rotationMicros_ += uint64_t(esp_timer_get_time() - started);
    startPhysicalWrite(false);
    const auto committed = commitFrame();
    if (committed != Status::Ok) abortFrame();
    return committed;
#else
    (void)source;
    (void)crop;
    (void)area;
    return Status::Unsupported;
#endif
  }

  Status flush(int32_t x, int32_t y, PixelView view, bool = true) override {
    if (!ready()) return save(Status::NotInitialized);
    if (!view.valid() || view.width > Width || view.height > Height ||
        !inside({x, y, static_cast<int32_t>(view.width), static_cast<int32_t>(view.height)})) {
      return save(Status::InvalidArgument);
    }
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (physicalTargetTouched_) return save(Status::Unsupported);
    logicalTargetTouched_ = true;
    if (staged_) {
      uint16_t *out = staging_ + size_t(y) * Width + x;
      if (view.order == nice_gfx::PixelOrder::Native && view.stride == Width &&
          view.data == reinterpret_cast<const uint8_t *>(out)) return save(Status::Ok);
      for (size_t row = 0; row < view.height; ++row) {
        const uint8_t *in = view.data + 2 * row * view.stride;
        if (view.order == nice_gfx::PixelOrder::Native) std::memmove(out, in, view.width * sizeof(uint16_t));
        else for (size_t column = 0; column < view.width; ++column) {
          out[column] = uint16_t(in[2 * column]) << 8 | in[2 * column + 1];
        }
        out += Width;
      }
      return save(Status::Ok);
    }
    // Direct writes are not reflected in the staging image. Its next full
    // frame will repopulate it entirely before staged partials are eligible.
    stagingValid_ = false;
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    if (rotationClient_ && !frameOpen() && brightnessKeep_ == 255 &&
        view.width == Width && view.height == Height) {
      NativeFramebuffer target{};
      const Status mapped = physical_.mapFullOverwrite(target);
      if (mapped != Status::Unsupported && mapped != Status::Ok) return save(mapped);
      if (mapped == Status::Ok && validPhysicalTarget(target)) {
        // The SDK synchronizes the entire declared input picture. A cropped
        // stride may have no padding on its last row. Ineligible sources
        // and input aliasing the output use the existing logical buffer.
        if (!canRotatePacked(view) ||
            overlaps(view.data, FrameBytes, target.pixels, target.bytes)) {
          if (view.stride == Width) std::memmove(staging_, view.data, FrameBytes);
          else for (size_t row = 0; row < Height; ++row)
            std::memmove(staging_ + row * Width, view.data + 2 * row * view.stride, 2 * Width);
          view = {staging_, Width, Height, Width, view.order};
        }
        const Status rotated = rotateInto({0, 0, Width, Height}, target, view);
        if (rotated == Status::Ok) return save(rotated);
        // The blocking engine has released the source. Replace every pixel
        // through the stripe path before allowing this frame to be published.
        ++rotationFallbacks_;
      }
    }
#endif
#endif
    return save(flushRotated(x, y, view, activeBrightness()));
  }

 private:
  uint8_t activeBrightness() const {
    return physical_.frameOpen() ? frameKeep_ : brightnessKeep_;
  }

  Status flushRotated(int32_t x, int32_t y, PixelView view, uint8_t keep) {
    for (size_t top = 0; top < view.height; top += TileRows) {
      const size_t rows = std::min(TileRows, view.height - top);
      if (view.order == nice_gfx::PixelOrder::Native) transpose<false>(view, top, rows);
      else transpose<true>(view, top, rows);
      if (keep != 255) platform::detail::copyDimRotatedRgb565(tile_, tile_, rows * view.width, keep);
      const int32_t left = Height - y - static_cast<int32_t>(top + rows);
      // The receiving call is synchronous, so the next stripe can reuse the
      // same rotation buffer even on a transport that otherwise supports DMA.
      const Status result = physical_.flush(left, x, {tile_, rows, view.width}, false);
      if (result != Status::Ok) return result;
    }
    return Status::Ok;
  }

 public:
  Status window(int32_t x0, int32_t y0, int32_t x1, int32_t y1) override {
    window_ = {};
    cursor_ = 0;
    if (!ready()) return save(Status::NotInitialized);
    if (x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0 || x1 >= Width || y1 >= Height) {
      return save(Status::InvalidArgument);
    }
    window_ = {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
    return save(Status::Ok);
  }

  // The usual View path is flush(). These methods also honor NICE_GFX's
  // sequential window writes for direct drawing and diagnostic fills.
  Status pixels(PixelView view, bool = false) override {
    if (!ready()) return save(Status::NotInitialized);
    if (!view.valid() || !window_.width || view.width > remaining() || view.height > remaining() / view.width) {
      return save(Status::InvalidArgument);
    }
    const size_t width = static_cast<size_t>(window_.width);
    if (view.width == width && cursor_ % width == 0) {
      const Status result = flush(window_.x, window_.y + static_cast<int32_t>(cursor_ / width), view, false);
      if (result == Status::Ok) cursor_ += view.width * view.height;
      return result;
    }
    for (size_t row = 0; row < view.height; ++row) {
      size_t source = 0;
      while (source < view.width) {
        const size_t column = cursor_ % width;
        const size_t count = std::min(view.width - source, width - column);
        const PixelView run(view.data + 2 * (row * view.stride + source), count, 1, 0, view.order);
        const Status result = flush(window_.x + static_cast<int32_t>(column),
            window_.y + static_cast<int32_t>(cursor_ / width), run, false);
        if (result != Status::Ok) return result;
        source += count;
        cursor_ += count;
      }
    }
    return save(Status::Ok);
  }

  Status fill(uint16_t color, uint32_t count) override {
    if (!ready()) return save(Status::NotInitialized);
    if (!count) return save(Status::Ok);
    if (!window_.width || count > remaining()) return save(Status::InvalidArgument);
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    if (physicalTargetTouched_) return save(Status::Unsupported);
    logicalTargetTouched_ = true;
#endif
    const size_t width = static_cast<size_t>(window_.width);
    while (count) {
      const size_t column = cursor_ % width;
      const size_t fullRows = column == 0 ? count / width : 0;
      const size_t run = fullRows ? width : std::min<size_t>(count, width - column);
      const size_t rows = fullRows ? fullRows : 1;
      const DirtyRect logical{window_.x + static_cast<int32_t>(column),
          window_.y + static_cast<int32_t>(cursor_ / width), static_cast<int32_t>(run), static_cast<int32_t>(rows)};
      const size_t written = rows * run;
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
      if (staged_) {
        auto *destination = staging_ + size_t(logical.y) * Width + logical.x;
        for (size_t row = 0; row < rows; ++row) std::fill_n(destination + row * Width, run, color);
      } else
#endif
      {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
        stagingValid_ = false;
#endif
        const DirtyRect rect = toPhysical(logical);
        Status result = physical_.window(rect.x, rect.y, rect.x + rect.width - 1, rect.y + rect.height - 1);
        if (result == Status::Ok) {
          const auto keep = activeBrightness();
          const auto output = keep == 255 ? color : uint16_t(platform::detail::dimRotatedRgb565(color, keep));
          result = physical_.fill(output, static_cast<uint32_t>(written));
        }
        if (result != Status::Ok) return save(result);
      }
      cursor_ += written;
      count -= static_cast<uint32_t>(written);
    }
    return save(Status::Ok);
  }

 private:
  void releaseStage() {
#if NICE_GFX_S31_RGB_PORTRAIT_PPA
    releaseCachedSources();
    releasePagerPanes();
    if (rotationClient_) ppa_unregister_client(rotationClient_);
    if (staging_) heap_caps_free(staging_);
    rotationClient_ = nullptr;
    staging_ = nullptr;
    staged_ = stagingValid_ = false;
    fullCompositionFrame_ = logicalTargetTouched_ = physicalTargetTouched_ = false;
    physicalCompositionStatus_ = Status::Ok;
    damageCount_ = 0;
#endif
  }

#if NICE_GFX_S31_RGB_PORTRAIT_PPA
  static constexpr size_t FrameBytes = size_t(Width) * Height * sizeof(uint16_t);
  static constexpr size_t RotatedAllocationBytes = (FrameBytes + 63u) & ~size_t(63u);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  static constexpr size_t RotatedSourceSlots = 3;
#else
  static constexpr size_t RotatedSourceSlots = 2;
#endif
  struct RotatedSource {
    uint16_t *pixels = nullptr;
    const uint8_t *source = nullptr;
    uint64_t owner = 0, revision = 0;
    size_t stride = 0;
    PixelOrder order = PixelOrder::Native;
    uint64_t used = 0;
  };


  static constexpr size_t MaxPagerPanes = 8;
  struct RotatedPagerPane {
    uint16_t *pixels = nullptr;
    const uint8_t *source = nullptr;
    size_t bytes = 0, pitch = 0, inputStride = 0, inputHeight = 0;
    uint64_t owner = 0, revision = 0, used = 0;
    PixelOrder order = PixelOrder::Native;
    DirtyRect band{};
  };

  static size_t pagerPaneBytes(const FrameSource &source) {
    return source.pixels.stride * source.pixels.height * sizeof(uint16_t);
  }

  bool validPagerPane(const FrameSource &source, const DirtyRect &band) const {
    const auto &image = source.pixels;
    if (!source.owner || !source.revision || !image.valid() || image.width > Width ||
        image.height > Height || image.stride >= 0x4000 ||
        (image.order != PixelOrder::Native && image.order != PixelOrder::Wire) ||
        band.x || band.y < 0 || band.height <= 0 || band.width != int32_t(image.width) ||
        size_t(band.y) > image.height || size_t(band.height) > image.height - size_t(band.y))
      return false;
    const auto bytes = pagerPaneBytes(source);
    if (!validRam(image.data, bytes) || overlaps(image.data, bytes, staging_, FrameBytes)) return false;
    for (const auto &pane : pagerPanes_) if (overlaps(image.data, bytes, pane.pixels, pane.bytes)) return false;
    return true;
  }

  RotatedPagerPane *lookupPagerPane(const FrameSource &source, const DirtyRect &band) {
    for (auto &pane : pagerPanes_) if (pane.source == source.pixels.data && pane.owner == source.owner &&
        pane.revision == source.revision && pane.inputStride == source.pixels.stride &&
        pane.inputHeight == source.pixels.height && pane.order == source.pixels.order &&
        pane.band.y == band.y && pane.band.width == band.width && pane.band.height == band.height) return &pane;
    return nullptr;
  }

  void releasePagerPanes() {
    for (auto &pane : pagerPanes_) {
      if (pane.pixels) heap_caps_free(pane.pixels);
      pane = {};
    }
    pagerSourceClock_ = 0;
  }

  static size_t viewBytes(const FrameSource &source) { return source.pixels.stride * Height * sizeof(uint16_t); }

  static bool validRam(const void *p, size_t bytes, bool wordAligned = true) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(p);
    if (!base || !bytes || (wordAligned && (base & 1u)) || base > UINTPTR_MAX - bytes) return false;
    const auto *last = reinterpret_cast<const void *>(base + bytes - 1);
    return (esp_ptr_internal(p) && esp_ptr_internal(last)) ||
           (esp_ptr_external_ram(p) && esp_ptr_external_ram(last));
  }

#if defined(CONFIG_IDF_TARGET_ESP32S31)
  static bool canRotatePacked(PixelView view) {
    if (view.stride != Width || (reinterpret_cast<uintptr_t>(view.data) & 1u)) return false;
    if (validRam(view.data, FrameBytes)) return true;
    // An unencrypted memory-mapped flash image can be the SRM input just
    // like a native-orientation blit. Encrypted images use CPU-visible bytes.
    return esp_ptr_in_drom(view.data) && esp_ptr_in_drom(view.data + FrameBytes - 1) &&
           !platform::flashEncryptionEnabled();
  }
#endif

  static bool overlaps(const void *a, size_t aBytes, const void *b, size_t bBytes) {
    const uintptr_t x = reinterpret_cast<uintptr_t>(a), y = reinterpret_cast<uintptr_t>(b);
    return a && b && (x <= y ? y - x < aBytes : x - y < bBytes);
  }

  static size_t deckImageBytes(PixelView pixels) {
    return ((pixels.height - 1) * pixels.stride + pixels.width) * sizeof(uint16_t);
  }

  static bool validDeckImage(PixelView pixels) {
    return pixels.valid() && pixels.order == PixelOrder::Native && pixels.height <= 0x3fff && pixels.stride <= 0x3fff &&
           validRam(pixels.data, deckImageBytes(pixels));
  }

  static bool validDeckContent(const DirtyRect &rect, int32_t width, int32_t height) {
    return rect.x >= 0 && rect.y >= 0 && rect.width > 0 && rect.height > 0 &&
           rect.width <= width - rect.x && rect.height <= height - rect.y;
  }

  bool validSource(const FrameSource &source) const {
    const auto &view = source.pixels;
    if (!source.owner || !source.revision || !view.valid() || view.width != Width || view.height != Height ||
        view.stride > 0x3fff || (view.order != PixelOrder::Native && view.order != PixelOrder::Wire)) return false;
    const size_t bytes = viewBytes(source);
    if (!validRam(view.data, bytes) || overlaps(view.data, bytes, staging_, FrameBytes)) return false;
    for (const auto &slot : rotatedSources_) {
      if (slot.pixels && overlaps(view.data, bytes, slot.pixels, RotatedAllocationBytes)) return false;
    }
    return true;
  }

  static bool matches(const RotatedSource &slot, const FrameSource &source) {
    const auto &view = source.pixels;
    return slot.pixels && slot.source == view.data && slot.owner == source.owner &&
        slot.stride == view.stride && slot.order == view.order;
  }

  RotatedSource *findRotatedSource(const FrameSource &source) {
    for (auto &slot : rotatedSources_) {
      if (!matches(slot, source) || slot.revision != source.revision) continue;
      slot.used = ++rotatedSourceClock_;
      return &slot;
    }
    return nullptr;
  }

  bool canUseRotatedSlot(const RotatedSource &slot, size_t index) const {
    if (slot.pixels || index < 2) return true;
    constexpr uint32_t caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    // The extra P4 slot keeps the next page warm beside a two-source
    // overlay. Preserve room for four more surfaces and normal allocation.
    return heap_caps_get_free_size(caps) / RotatedAllocationBytes >= 5 &&
        heap_caps_get_largest_free_block(caps) >= RotatedAllocationBytes + 63u;
  }

  RotatedSource *resolveCachedSource(const FrameSource &source, const RotatedSource *keep, bool replace) {
    if (auto *ready = findRotatedSource(source)) return ready;
    const auto &view = source.pixels;
    RotatedSource *unused = nullptr;
    RotatedSource *previous = nullptr;
    RotatedSource *oldest = nullptr;
    for (size_t index = 0; index < RotatedSourceSlots; ++index) {
      auto &slot = rotatedSources_[index];
      if (keep == &slot) continue;
      if (matches(slot, source)) previous = &slot;
      if (!slot.source && !unused && canUseRotatedSlot(slot, index)) unused = &slot;
      if (slot.pixels && (!oldest || slot.used < oldest->used)) oldest = &slot;
    }
    auto *slot = previous ? previous : unused;
    if (!slot && replace) slot = oldest;
    if (!slot) return nullptr;
    if (!slot->pixels) slot->pixels = static_cast<uint16_t *>(heap_caps_aligned_calloc(
        64, RotatedAllocationBytes / sizeof(uint16_t), sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!slot->pixels && replace) slot = oldest;
    if (!slot || !slot->pixels) return nullptr;

    slot->source = nullptr;
    ppa_srm_oper_config_t op{};
    op.in.buffer = view.data;
    op.in.pic_w = view.stride;
    op.in.pic_h = op.in.block_h = Height;
    op.in.block_w = Width;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = slot->pixels;
    op.out.buffer_size = RotatedAllocationBytes;
    op.out.pic_w = Height;
    op.out.pic_h = Width;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.rotation_angle = PPA_SRM_ROTATION_ANGLE_270;
    op.byte_swap = view.order == PixelOrder::Wire;
    op.scale_x = op.scale_y = 1.0f;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    if (ppa_do_scale_rotate_mirror(rotationClient_, &op) != ESP_OK ||
        esp_cache_msync(slot->pixels, RotatedAllocationBytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C) != ESP_OK) return nullptr;
    *slot = {slot->pixels, view.data, source.owner, source.revision, view.stride, view.order, ++rotatedSourceClock_};
    return slot;
  }

  void releaseCachedSources() {
    for (auto &slot : rotatedSources_) {
      if (slot.pixels) heap_caps_free(slot.pixels);
      slot = {};
    }
    rotatedSourceClock_ = 0;
  }

  static size_t mappedFrameBytes(const NativeFramebuffer &output) {
    return output.stride * output.height * sizeof(uint16_t);
  }

  static bool validPhysicalTarget(const NativeFramebuffer &output) {
    // Cache operations cover whole rows, including any bytes past the viewport.
    if (!output.pixels || output.width != Height || output.height != Width) return false;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    if (output.stride < Height || output.stride > 0x3fff) return false;
#else
    if (output.stride != Height) return false;
#endif
    const size_t bytes = mappedFrameBytes(output);
    return output.bytes >= bytes && validRam(output.pixels, bytes);
  }

  Status mapPhysicalTarget(NativeFramebuffer &output) {
    if (recoloringStage_) return Status::Unsupported;
    const auto mapped = physical_.mapNativeFramebuffer(output);
    if (mapped != Status::Ok) return mapped;
    if (!validPhysicalTarget(output)) return Status::Unsupported;
    const size_t bytes = mappedFrameBytes(output);
    if (overlaps(output.pixels, bytes, staging_, FrameBytes)) return Status::Unsupported;
    for (const auto &slot : rotatedSources_) {
      if (slot.pixels && overlaps(output.pixels, bytes, slot.pixels, RotatedAllocationBytes)) return Status::Unsupported;
    }
    return Status::Ok;
  }

  void startPhysicalWrite(bool zoom) {
    physicalTargetTouched_ = true;
    physicalZoomFrame_ = zoom;
    physicalPagerFrame_ = physicalSlideFrame_ = false;
    staged_ = stagingValid_ = false;
  }

  Status syncPhysicalRows(uint16_t *output, size_t bytes) {
    physicalCompositionStatus_ = esp_cache_msync(output, bytes,
        ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED) == ESP_OK ? Status::Ok : Status::IoError;
    return save(physicalCompositionStatus_);
  }

  Status syncPhysicalRows(const NativeFramebuffer &output, int32_t firstRow, int32_t lastRow) {
    if (output.cpuWritebackAtCommit) {
      physicalCompositionStatus_ = Status::Ok;
      return save(physicalCompositionStatus_);
    }
    return syncPhysicalRows(output.pixels + size_t(firstRow) * output.stride,
                            size_t(lastRow - firstRow) * output.stride * sizeof(uint16_t));
  }

  Status dimPhysicalDamage(const NativeFramebuffer &output) {
    int32_t firstRow = Width, lastRow = 0;
    for (size_t index = 0; index < damageCount_; ++index) {
      const auto &area = damage_[index];
      firstRow = std::min(firstRow, area.x);
      lastRow = std::max(lastRow, area.x + area.width);
    }
    if (firstRow >= lastRow) return Status::Ok;
    const size_t pixels = size_t(lastRow - firstRow) * Height;
    auto *first = output.pixels + size_t(firstRow) * output.stride;
    const auto started = esp_timer_get_time();
    Status result;
    if (output.stride == Height && damageCount_ == 1 && damage_[0].height == Height && pixels >= 32768) {
      result = dimContiguousPhysicalDamage(output.pixels, first, pixels);
    } else {
      platform::detail::dimRotatedRgb565Damage(output.pixels, Height, damage_, damageCount_, firstRow, lastRow,
                                               frameKeep_, output.stride);
      result = syncPhysicalRows(output, firstRow, lastRow);
    }
    brightnessDimMicros_ += uint64_t(esp_timer_get_time() - started);
    return result;
  }

  Status dimContiguousPhysicalDamage(uint16_t *output, uint16_t *first, size_t pixels) {
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
    if (frameKeep_ && pixels >= 2 * 65536) {
      namespace rows = platform::detail;
      const rows::Rgb565DimLut lut(frameKeep_);
      const Status parallel = rows::tryDrawPhysicalRows(output, Height, damage_, damageCount_,
          [&](const rows::PhysicalRowDamage &part, bool) {
            auto *start = output + size_t(part.firstRow) * Height;
            const size_t count = size_t(part.lastRow - part.firstRow) * Height;
            const size_t bytes = count * sizeof(uint16_t);
            // A preceding PPA or parallel composer may own these cache lines.
            if (esp_cache_msync(start, bytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C) != ESP_OK) return Status::IoError;
            lut.apply(start, count);
            return rows::syncPhysicalRowDamage(start, bytes);
          });
      if (parallel != Status::Unsupported) {
        if (parallel == Status::Ok) ++parallelBrightnessFrames_;
        return parallel;
      }
      lut.apply(first, pixels);
      return syncPhysicalRows(first, pixels * sizeof(uint16_t));
    }
#else
    (void)output;
#endif
    platform::detail::dimFullRotatedRgb565(first, pixels, frameKeep_);
    return syncPhysicalRows(first, pixels * sizeof(uint16_t));
  }

  Status presentStage() {
    nice_gfx::NativeFramebuffer frame{};
    const Status mapped = physical_.mapNativeFramebuffer(frame);
    if (mapped != Status::Ok && mapped != Status::Unsupported) return mapped;
    const bool compatible = mapped == Status::Ok && validPhysicalTarget(frame) &&
        !overlaps(frame.pixels, mappedFrameBytes(frame), staging_, FrameBytes);
    for (size_t index = 0; index < damageCount_; ++index) {
      const DirtyRect &area = damage_[index];
      const auto rotation = compatible ? rotateInto(area, frame, {staging_, Width, Height}) : Status::Unsupported;
      if (rotation == Status::Ok) continue;
      if (rotation != Status::Unsupported) return rotation;
      ++rotationFallbacks_;
      const Status fallback = flushRotated(area.x, area.y,
          {staging_ + size_t(area.y) * Width + area.x, size_t(area.width), size_t(area.height), Width},
          compatible ? 255 : frameKeep_);
      if (fallback != Status::Ok) return fallback;
    }
    return compatible && frameKeep_ != 255 ? dimPhysicalDamage(frame) : Status::Ok;
  }

  Status rotateInto(const DirtyRect &area, const nice_gfx::NativeFramebuffer &frame, PixelView source) {
    // The SDK invalidates complete output rows for a crop. Inherited pixels
    // are already published to PSRAM by the physical backend; preserve any
    // cache lines shared with a prior CPU fallback before the next rotation.
    const auto output = toPhysical(area);
    auto *rows = frame.pixels + size_t(output.y) * frame.stride;
    const size_t bytes = size_t(output.height) * frame.stride * sizeof(uint16_t);
    const int64_t started = esp_timer_get_time();
    if (size_t(output.width) != frame.stride && esp_cache_msync(rows, bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M) != ESP_OK)
      return Status::Unsupported;
    ppa_srm_oper_config_t op{};
    op.in.buffer = source.data;
    op.in.pic_w = Width;
    op.in.pic_h = Height;
    op.in.block_offset_x = area.x;
    op.in.block_offset_y = area.y;
    op.in.block_w = area.width;
    op.in.block_h = area.height;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = frame.pixels;
    op.out.buffer_size = frame.bytes;
    op.out.pic_w = frame.stride;
    op.out.pic_h = frame.height;
    op.out.block_offset_x = output.x;
    op.out.block_offset_y = output.y;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.rotation_angle = PPA_SRM_ROTATION_ANGLE_270;
    op.byte_swap = source.order == PixelOrder::Wire;
    op.scale_x = op.scale_y = 1.0f;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    const auto rotated = ppa_do_scale_rotate_mirror(rotationClient_, &op);
    if (rotated == ESP_ERR_INVALID_ARG || rotated == ESP_ERR_NOT_SUPPORTED) return Status::Unsupported;
    if (rotated != ESP_OK) return Status::IoError;
    if (esp_cache_msync(rows, bytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C) != ESP_OK) return Status::IoError;
    ++rotatedRegions_;
    rotationMicros_ += uint64_t(esp_timer_get_time() - started);
    return Status::Ok;
  }

  uint16_t *staging_ = nullptr;
  ppa_client_handle_t rotationClient_ = nullptr;
  bool staged_ = false;
  bool stagingValid_ = false;
  bool recoloringStage_ = false;
  bool cachedCompositionEnabled_ = false;
  bool cachedZoomEnabled_ = false;
  bool cachedPagerEnabled_ = false;
  bool cachedSlideEnabled_ = false;
  bool fullCompositionFrame_ = false;
  bool logicalTargetTouched_ = false;
  bool physicalTargetTouched_ = false;
  bool physicalBrightnessApplied_ = false;
  bool physicalZoomFrame_ = false;
  bool physicalPagerFrame_ = false;
  bool physicalSlideFrame_ = false;
  Status physicalCompositionStatus_ = Status::Ok;
  RotatedSource rotatedSources_[RotatedSourceSlots]{};
  uint64_t rotatedSourceClock_ = 0;
  RotatedPagerPane pagerPanes_[MaxPagerPanes]{};
  uint64_t pagerSourceClock_ = 0;
  uint16_t zoomColumns_[Height]{};
  size_t damageCount_ = 0;
  DirtyRect damage_[16]{};
#endif

  static constexpr size_t TileRows = 16;
  // View::refresh emits at most 16 dirty rectangles.
  static constexpr size_t MaxDamage = 16;

  static bool inside(const DirtyRect &rect) {
    return rect.x >= 0 && rect.y >= 0 && rect.width > 0 && rect.height > 0 &&
        rect.width <= Width - rect.x && rect.height <= Height - rect.y;
  }

  static bool contains(const DirtyRect &outer, const DirtyRect &inner) {
    return inner.x >= outer.x && inner.y >= outer.y &&
        inner.x + inner.width <= outer.x + outer.width && inner.y + inner.height <= outer.y + outer.height;
  }

  static DirtyRect toPhysical(const DirtyRect &rect) {
    return {Height - rect.y - rect.height, rect.x, rect.height, rect.width};
  }

  template<bool Wire> void transpose(PixelView view, size_t top, size_t rows) {
    for (size_t column = 0; column < view.width; ++column) {
      uint16_t *output = tile_ + column * rows;
      for (size_t row = 0; row < rows; ++row) {
        const uint8_t *source = view.data + 2 * ((top + rows - 1 - row) * view.stride + column);
        if constexpr (Wire) output[row] = static_cast<uint16_t>((uint16_t(source[0]) << 8) | source[1]);
        else std::memcpy(output + row, source, sizeof(uint16_t));
      }
    }
  }

  size_t remaining() const { return static_cast<size_t>(window_.pixels()) - cursor_; }
  Status save(Status value) { return status_ = value; }

  nice_gfx::Backend &physical_;
  alignas(64) uint16_t tile_[Width * TileRows];
  DirtyRect window_{};
  size_t cursor_ = 0;
  uint32_t committed_ = 0;
  uint32_t rotatedRegions_ = 0;
  uint32_t rotationFallbacks_ = 0;
  uint64_t rotationMicros_ = 0;
  uint32_t composedPhysicalFrames_ = 0;
  uint32_t composedPhysicalZoomFrames_ = 0;
  uint32_t composedPhysicalPagerFrames_ = 0;
  uint32_t composedPhysicalSlideFrames_ = 0;
  uint32_t parallelSlideOperations_ = 0;
  uint32_t parallelVerticalScrollFrames_ = 0;
  uint32_t ppaVerticalScrollFrames_ = 0;
  uint32_t parallelZoomOperations_ = 0;
  uint32_t parallelBrightnessFrames_ = 0;
  uint64_t brightnessDimMicros_ = 0;
  uint64_t physicalCompositionMicros_ = 0;
  uint64_t physicalZoomMicros_ = 0;
  Status status_ = Status::NotInitialized;
  bool started_ = false;
  uint8_t brightnessKeep_ = 255;
  uint8_t frameKeep_ = 255;
  uint8_t presentedKeep_ = 255;
};

} // namespace nice_gfx

#undef NICE_GFX_S31_RGB_PORTRAIT_PPA
