#pragma once
#include "../../Platform/ESP32/Video/Esp32Video.h"

#if defined(CONFIG_IDF_TARGET_ESP32P4) && SOC_MIPI_DSI_SUPPORTED && SOC_PPA_SUPPORTED
#include "../RetainedLayers.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <esp_cache.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <esp_timer.h>

namespace nice_gfx {
// The JC4880 scans a 480x800 panel. Logical pixels and damage rectangles use
// an 800x480 landscape frame composed into an inactive display buffer.
class Jc4880AtomicScanout : public nice_gfx::Esp32Mipi {
  using Status = nice_gfx::Status;
  using Rect = nice_gfx::DirtyRect;
  using Source = nice_gfx::FrameSource;
  using View = nice_gfx::PixelView;
  using Order = nice_gfx::PixelOrder;
  using Configuration = nice_gfx::MipiConfig;
  static constexpr int Width = 800, Height = 480;
  static constexpr int PanelWidth = Height, PanelHeight = Width;
  static constexpr size_t FrameBytes = size_t(Width) * Height * 2;

  bool ownsTripleScanout() const override { return true; }

  struct Revision {
    bool native = false;
    uint64_t owner = 0, field = 0, uiOwner = 0, ui = 0;
    size_t count = 0;
    Rect areas[8]{};
  };
  Revision revisions_[3]{}, nextRevision_{};
  uint16_t *frames_[3]{}, *logical_ = nullptr;
  int front_ = 0, queued_ = -1, drawing_ = -1;
  unsigned fences_ = 2;
  uint32_t baseline_ = 0, presentStamp_ = 0;
  bool composed_ = false, asynchronous_ = false, logicalCurrent_ = true;
  bool dirty_ = false, queuedScaled_ = false, nextLogicalCurrent_ = false;
  std::atomic<bool> verify_{false}, partial_{true};
  std::atomic<uint32_t> confirmed_{0};
  Status queueStatus_ = Status::Ok;
  retained_layers::LogicalScanoutDamage<Width, Height, 3> logicalDamage_;
  nice_gfx::DirtyRegions<16> declared_;
  bool mapped_ = false, direct_ = false, coherent_ = false;
  void noteMappedDamage() {
    if (declared_.empty()) logicalDamage_.damage(full());
    else for (size_t i=0; i<declared_.size(); ++i) logicalDamage_.damage(declared_[i]);
  }

  static Configuration configured(Configuration config) {
    config.controller = nice_gfx::VideoController::ST7701;
    config.useFramebuffer = config.usePpa = config.frameAtomic = true;
    config.dpi.num_fbs = 3;
    return config;
  }
  static bool inside(const Rect& r, int width, int height) {
    return r.x >= 0 && r.y >= 0 && r.width > 0 && r.height > 0 &&
      r.x <= width && r.y <= height && r.width <= width - r.x && r.height <= height - r.y;
  }
  static bool sameRect(const Rect& a, const Rect& b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
  }
  static Rect full() { return {0, 0, Width, Height}; }
  static bool overlaps(const void* a, size_t n, const void* b, size_t m) {
    const auto a0 = reinterpret_cast<uintptr_t>(a), b0 = reinterpret_cast<uintptr_t>(b);
    return a0 && b0 && n && m && (a0 <= b0 ? b0-a0 < n : a0-b0 < m);
  }
  bool ramView(const View& view) const {
    if (!view.valid() || view.order != Order::Native || view.stride > 0x3fff ||
        view.height > SIZE_MAX / view.stride / 2) return false;
    const size_t bytes = view.stride * view.height * 2;
    const auto base = reinterpret_cast<uintptr_t>(view.data);
    if ((base & 1) || base > UINTPTR_MAX - bytes) return false;
    const auto* end = reinterpret_cast<const void*>(base + bytes - 1);
    if (!(esp_ptr_internal(view.data) && esp_ptr_internal(end)) &&
        !(esp_ptr_external_ram(view.data) && esp_ptr_external_ram(end))) return false;
    for (const auto* frame : frames_)
      if (overlaps(view.data, bytes, frame, FrameBytes)) return false;
    return true;
  }
  static Status operation(esp_err_t result) {
    const Status status = convert(result);
    return status == Status::Unsupported ? Status::IoError : status;
  }
  Status retire(bool block) {
    if (queueStatus_ != Status::Ok || queued_ < 0) return queueStatus_;
    const int64_t start = esp_timer_get_time();
    while (uint32_t(mipiFrameSequence_.load(std::memory_order_acquire) - baseline_) < fences_) {
      if (!block) return Status::Busy;
      if (esp_timer_get_time() - start > 250000) return queueStatus_ = Status::IoError;
      xSemaphoreTake(mipiFrameFence_, 1);
    }
    // Prefer the DMA interrupt timestamp. Older backends only expose fence completion.
#if defined(NICE_GFX_MIPI_DMA_TIMESTAMP_AVAILABLE) && NICE_GFX_MIPI_DMA_TIMESTAMP_AVAILABLE
    presentStamp_ = mipiDmaTimestamp(baseline_ + fences_);
#else
    presentStamp_ = 0;
#endif
    if (!presentStamp_) presentStamp_ = static_cast<uint32_t>(esp_timer_get_time());
    front_ = queued_;
    queued_ = -1;
    if (queuedScaled_) confirmed_.fetch_add(1, std::memory_order_release);
    queuedScaled_ = false;
    return Status::Ok;
  }
  int spare() const {
    for (int i = 0; i < 3; ++i) if (i != front_ && i != queued_) return i;
    return -1;
  }
  Status rotate(const View& view, const Rect& input, const Rect& logicalOut,
                float factor, uint16_t* target) {
    ppa_srm_oper_config_t op{};
    op.in.buffer = view.data;
    op.in.pic_w = view.stride;
    op.in.pic_h = view.height;
    op.in.block_offset_x = input.x;
    op.in.block_offset_y = input.y;
    op.in.block_w = input.width;
    op.in.block_h = input.height;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = target;
    op.out.buffer_size = FrameBytes;
    op.out.pic_w = PanelWidth;
    op.out.pic_h = PanelHeight;
    op.out.block_offset_x = PanelWidth - (logicalOut.y + logicalOut.height);
    op.out.block_offset_y = logicalOut.x;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.rotation_angle = PPA_SRM_ROTATION_ANGLE_270;
    op.scale_x = op.scale_y = factor;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    return operation(ppa_do_scale_rotate_mirror(ppaCopy_, &op));
  }
  Status materialize() {
    if (!logical_) return Status::NotInitialized;
    if (logicalCurrent_) return Status::Ok;
    const Status retired = retire(true);
    if (retired != Status::Ok) return retired;
    ppa_srm_oper_config_t op{};
    op.in.buffer = frames_[front_];
    op.in.pic_w = op.in.block_w = PanelWidth;
    op.in.pic_h = op.in.block_h = PanelHeight;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = logical_;
    op.out.buffer_size = FrameBytes;
    op.out.pic_w = Width;
    op.out.pic_h = Height;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.rotation_angle = PPA_SRM_ROTATION_ANGLE_90;
    op.scale_x = op.scale_y = 1;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    Status status = operation(ppa_do_scale_rotate_mirror(ppaCopy_, &op));
    if (status == Status::Ok)
      status = operation(esp_cache_msync(logical_, FrameBytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C));
    logicalCurrent_ = status == Status::Ok;
    return status;
  }
  Status fullComposite(const nice_gfx::ScaledFrameComposition& c, uint16_t* target) {
    const auto& view = c.background.pixels;
    Status result = rotate(view, {0, 0, int(view.width), int(view.height)}, full(),
                           float(c.factor) / c.divisor, target);
    for (size_t i = 0; result == Status::Ok && i < c.areaCount; ++i)
      result = rotate(c.overlay.pixels, c.areas[i], c.areas[i], 1, target);
    return result;
  }
#if defined(NICE_GFX_JC4880_VERIFY_SCANOUT) && NICE_GFX_JC4880_VERIFY_SCANOUT
  Status verifyPhysical(const nice_gfx::ScaledFrameComposition& c, uint16_t* target,
                        bool partial) {
    auto* reference = static_cast<uint16_t*>(heap_caps_aligned_alloc(
      64, FrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!reference) {
      Serial.println("VERIFY_PRESENT error=memory");
      return Status::NoMemory;
    }
    auto proof = fullComposite(c, reference);
    if (proof == Status::Ok)
      proof = operation(esp_cache_msync(reference, FrameBytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C));
    if (proof == Status::Ok)
      proof = operation(esp_cache_msync(target, FrameBytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C));
    unsigned differences = 0, first = 0, uiDifferences = 0;
    unsigned red = 0, green = 0, blue = 0;
    uint64_t channelError = 0;
    if (proof == Status::Ok) for (unsigned i = 0; i < FrameBytes / 2; ++i) {
      if (reference[i] == target[i]) continue;
      if (!differences) first = i;
      ++differences;
      const Rect logicalPoint{int(i / PanelWidth), PanelWidth - 1 - int(i % PanelWidth), 1, 1};
      for (size_t j = 0; j < c.areaCount; ++j) if (retained_layers::contains(c.areas[j], logicalPoint)) {
        ++uiDifferences;
        break;
      }
      const unsigned dr = abs(int(target[i] >> 11) - int(reference[i] >> 11));
      const unsigned dg = abs(int((target[i] >> 5) & 63) - int((reference[i] >> 5) & 63));
      const unsigned db = abs(int(target[i] & 31) - int(reference[i] & 31));
      red = std::max(red, dr); green = std::max(green, dg); blue = std::max(blue, db);
      channelError += dr + dg + db;
    }
    const unsigned same = proof == Status::Ok && !differences;
    Serial.printf("VERIFY_PRESENT okay=%u quality=%u differences=%u x=%u y=%u partial=%u red=%u green=%u blue=%u ui_differences=%u channel_error=%llu\n",
      same, same, differences, first % PanelWidth, first / PanelWidth, unsigned(partial),
      red, green, blue, uiDifferences, (unsigned long long)channelError);
    heap_caps_free(reference);
    if (proof != Status::Ok) return proof;
    // Keep a proof failure visible in diagnostics and recover this frame from
    // the full source. Subsequent comparisons still use an independent target.
    return differences ? fullComposite(c, target) : Status::Ok;
  }
#endif
public:
  explicit Jc4880AtomicScanout(const Configuration& config) : Esp32Mipi(configured(config)) {}
  ~Jc4880AtomicScanout() override { end(); }
  Status begin() override {
    if (logical_) return Status::Ok;
    Status status = Esp32Mipi::begin();
    if (status != Status::Ok) return status;
    void *a = nullptr, *b = nullptr, *c = nullptr;
    const auto error = esp_lcd_dpi_panel_get_frame_buffer(panel_, 3, &a, &b, &c, static_cast<void**>(nullptr));
    if (error != ESP_OK || !ppaCopy_ || !ppaCacheLine_ || !mipiFrameFence_ ||
        !a || !b || !c || a == b || a == c || b == c) {
      end();
      return Status::Unsupported;
    }
    frames_[0] = static_cast<uint16_t*>(a);
    frames_[1] = static_cast<uint16_t*>(b);
    frames_[2] = static_cast<uint16_t*>(c);
    logical_ = static_cast<uint16_t*>(heap_caps_aligned_calloc(
      ppaCacheLine_, 1, FrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!logical_) { end(); return Status::NoMemory; }
    // DCS spans use logical panel bounds, even though their final destination
    // is the independent SDK portrait buffer.
    status = setRasterSize(Width, Height);
    if (status != Status::Ok) { end(); return status; }
    if (copyStats_) copyStats_->framebufferCount = 3;
    return Status::Ok;
  }
  void end() override {
    if (queued_ >= 0) retire(true);
    Esp32Mipi::end();
    heap_caps_free(logical_);
    logical_ = nullptr;
    for (auto& value : frames_) value = nullptr;
    for (auto& version : revisions_) version = Revision{};
    front_ = 0;
    queued_ = drawing_ = -1;
    confirmed_ = 0;
    presentStamp_ = 0;
    composed_ = dirty_ = queuedScaled_ = false;
    logicalCurrent_ = true;
    mapped_ = direct_ = coherent_ = false;
    declared_.clear();
    logicalDamage_.reset();
    queueStatus_ = Status::Ok;
  }
  bool supportsScaledFrame() const override { return logical_ != nullptr; }
  bool scaledFrameCompletions(uint64_t& count) const override {
    count = confirmed_.load(std::memory_order_acquire);
    return true;
  }
  Status confirmFrame(){return retire(true);}
  uint32_t presentMicros()const{return presentStamp_;}
  void verifyNext() { verify_.store(true, std::memory_order_release); }
  void partialPresentation(bool enabled) { partial_.store(enabled, std::memory_order_release); }
  Status readPhysical(nice_gfx::NativeFramebuffer& frame) {
    frame = {};
    if (!logical_) return Status::NotInitialized;
    const auto status = retire(true);
    if (status != Status::Ok) return status;
    auto* shown = frames_[front_];
    // The diagnostic readback type exposes writable storage. Do not reuse a
    // provenance certificate for this slot after lending it to the caller.
    logicalDamage_.forget(front_);
    revisions_[front_] = Revision{};
    const auto coherent = operation(esp_cache_msync(shown, FrameBytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C));
    if (coherent == Status::Ok)
      frame = {shown, PanelWidth, PanelHeight, PanelWidth, FrameBytes};
    return coherent;
  }
  Status beginDmaFrame(nice_gfx::NativeFramebuffer& frame) {
    frame = {};
    if (drawing_ >= 0) return Status::Busy;
    const auto status = beginFrame(nullptr, 0);
    if (status != Status::Ok) return status;
    direct_ = true;
    frame = {frames_[drawing_], PanelWidth, PanelHeight, PanelWidth, FrameBytes};
    return Status::Ok;
  }
  // Call after all DMA writes to the inactive physical buffer have completed.
  Status commitDmaFrame() {
    if (!direct_ || drawing_ < 0) return Status::InvalidArgument;
    nextRevision_ = Revision{};
    nextRevision_.owner = 1;
    nextLogicalCurrent_ = false;
    composed_ = asynchronous_ = coherent_ = true;
    return commitFrame();
  }
  Status mapNativeFramebuffer(nice_gfx::NativeFramebuffer& frame) override {
    frame = {};
    if (composed_ || direct_) return Status::Busy;
    const auto status = materialize();
    if (status != Status::Ok) return status;
    frame = {logical_, Width, Height, Width, FrameBytes};
    mapped_ = dirty_ = true;
    return Status::Ok;
  }
  Status copySurfaceRows(const nice_gfx::NativeFramebuffer& target, int32_t y,
                         View source) override {
    if (overlaps(target.pixels, target.bytes, logical_, FrameBytes)) return Status::Unsupported;
    for (const auto* frame : frames_)
      if (overlaps(target.pixels, target.bytes, frame, FrameBytes)) return Status::Unsupported;
    return Esp32Mipi::copySurfaceRows(target, y, source);
  }
  Status beginWrite() override {
    // Window writes populate the logical buffer. The base MIPI implementation
    // opens a different, portrait two-buffer transaction.
    return logical_ ? queueStatus_ : Status::NotInitialized;
  }
  Status beginFrame(const Rect* regions, size_t count) override {
    if (drawing_ >= 0) return Status::Ok;
    if (!logical_) return Status::NotInitialized;
    const auto status = retire(false);
    if (status != Status::Ok && status != Status::Busy) return status;
    declared_.clear();
    if (count && !regions) return Status::InvalidArgument;
    for (size_t i=0; i<count; ++i) {
      if (!inside(regions[i], Width, Height)) return Status::InvalidArgument;
      declared_.add(regions[i], Width, Height);
    }
    drawing_ = spare();
    return drawing_ >= 0 ? Status::Ok : Status::Busy;
  }
  Status present() override {
    if (!logical_) return Status::NotInitialized;
    if (drawing_ >= 0) return Status::Ok;
    if (!dirty_) return retire(true);
    const auto status = beginFrame(nullptr, 0);
    return status == Status::Ok ? commitFrame() : status;
  }
  Status abortFrame() override {
    if (drawing_ >= 0) {
      revisions_[drawing_] = Revision{};
      logicalDamage_.forget(drawing_);
    }
    mapped_ = direct_ = coherent_ = false;
    declared_.clear();
    logicalDamage_.cancel();
    drawing_ = -1;
    if (dirty_) logicalCurrent_ = false;
    composed_ = dirty_ = false;
    return Status::Ok;
  }
  Status commitFrame() override {
    if (drawing_ < 0) return retire(true);
    auto* output = frames_[drawing_];
    Status status = Status::Ok;
    if (!composed_ && !dirty_) { abortFrame(); return Status::Ok; }
    if (!composed_) {
      if (mapped_) noteMappedDamage();
      const View source(logical_, Width, Height, Width, Order::Native);
      status = logicalDamage_.paint(size_t(drawing_), [&](const Rect& rect) {
        return rotate(source, rect, rect, 1, output);
      });
    }
    if (status == Status::Ok) status = retire(true);
    if (status == Status::Ok && !coherent_)
      status = operation(esp_cache_msync(output, FrameBytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M));
    if (status == Status::Ok) {
      const int cpu = xTaskGetCoreID(nullptr);
      const int irq = mipiInterruptCore_.load(std::memory_order_acquire);
      status = operation(esp_lcd_panel_draw_bitmap(panel_, 0, 0, PanelWidth, 1, output));
      if (status == Status::Ok) {
        queued_ = drawing_;
        queuedScaled_ = composed_ && nextRevision_.owner != 0;
        fences_ = cpu >= 0 && irq == cpu && cpu == xPortGetCoreID() &&
          cpu == xTaskGetCoreID(nullptr) &&
          irq == mipiInterruptCore_.load(std::memory_order_acquire) ? 1 : 2;
        baseline_ = mipiFrameSequence_.load(std::memory_order_acquire);
        revisions_[drawing_] = composed_ ? nextRevision_ : Revision{};
        logicalCurrent_ = !composed_ || nextLogicalCurrent_;
        if (composed_) logicalDamage_.reset();
        else logicalDamage_.committed(size_t(drawing_));
      }
    }
    if (status != Status::Ok) {
      abortFrame();
      return status;
    }
    const bool wait = !(composed_ && asynchronous_);
    mapped_ = direct_ = coherent_ = false;
    declared_.clear();
    drawing_ = -1;
    composed_ = dirty_ = false;
    return wait ? retire(true) : Status::Ok;
  }
  Status composeScaledFrame(const nice_gfx::ScaledFrameComposition& c) override {
    const auto& field = c.background;
    const auto& ui = c.overlay;
    const auto& view = field.pixels;
    const auto& region = c.targetRegion;
    const bool native = c.factor == 1 && c.divisor == 1;
    const bool scaleOK = native || (c.factor == 5 && c.divisor == 4) ||
      ((c.factor == 2 || c.factor == 4) && c.divisor == 1);
    if (drawing_ < 0 || composed_ || direct_ || !scaleOK || !ramView(view) ||
        view.width * c.factor != Width * c.divisor ||
        view.height * c.factor != Height * c.divisor ||
        (!sameRect(region, Rect{}) && !sameRect(region, full())) ||
        c.areaCount > 8 || (c.areaCount && (!c.areas || !c.paintOverlay ||
          !ramView(ui.pixels) || ui.pixels.width != Width || ui.pixels.height != Height)))
      return Status::Unsupported;
    for (size_t i = 0; i < c.areaCount; ++i)
      if (!inside(c.areas[i], Width, Height)) return Status::Unsupported;
    if (field.damageCount > 32 || (field.damageCount && !field.damage) ||
        ui.damageCount > 8 || (ui.damageCount && !ui.damage)) return Status::Unsupported;
    for (size_t i = 0; i < field.damageCount; ++i)
      if (!inside(field.damage[i], int(view.width), int(view.height))) return Status::Unsupported;
    for (size_t i = 0; i < ui.damageCount; ++i)
      if (!inside(ui.damage[i], Width, Height)) return Status::Unsupported;

    bool retain = false;
    bool sameField = false;
    if (native && partial_.load(std::memory_order_acquire) && field.owner) for (int i = 0; i < 3; ++i) {
      if (i == front_ || i == queued_) continue;
      const auto& previous = revisions_[i];
      const bool identical = field.revision && previous.field == field.revision;
      const bool delta = field.baseRevision && field.damageCount && previous.field == field.baseRevision;
      if (!previous.native || previous.owner != field.owner || (!identical && !delta) ||
          previous.count != c.areaCount) continue;
      bool sameLayout = true;
      for (size_t j = 0; j < c.areaCount; ++j)
        sameLayout = sameLayout && sameRect(previous.areas[j], c.areas[j]);
      if (sameLayout) { drawing_ = i; retain = true; sameField = identical; if (identical) break; }
    }
    auto* output = frames_[drawing_];
    const auto previous = revisions_[drawing_];
    revisions_[drawing_] = Revision{};
    Status status = Status::Ok;
    if (!retain) status = fullComposite(c, output);
    else {
      const bool sameUi = ui.owner && previous.uiOwner == ui.owner && ui.revision && previous.ui == ui.revision;
      const bool uiDelta = ui.owner && previous.uiOwner == ui.owner && ui.baseRevision &&
        previous.ui == ui.baseRevision && ui.damageCount;
      status = retained_layers::paint<Width, Height>(
        c.areas, c.areaCount, field.damage, sameField ? 0 : field.damageCount,
        ui.damage, ui.damageCount, sameUi, uiDelta,
        [&](const Rect& rect) { return rotate(view, rect, rect, 1, output); },
        [&](const Rect& rect) { return rotate(ui.pixels, rect, rect, 1, output); });
    }
    if (status != Status::Ok) return status;
#if defined(NICE_GFX_JC4880_VERIFY_SCANOUT) && NICE_GFX_JC4880_VERIFY_SCANOUT
    if (field.owner && verify_.exchange(false, std::memory_order_acq_rel)) {
      status = verifyPhysical(c, output, retain);
      if (status != Status::Ok) return status;
    }
#endif
    nextRevision_ = Revision{};
    nextRevision_.native = native;
    nextRevision_.owner = field.owner;
    nextRevision_.field = field.revision;
    nextRevision_.uiOwner = ui.owner;
    nextRevision_.ui = ui.revision;
    nextRevision_.count = c.areaCount;
    for (size_t i = 0; i < c.areaCount; ++i) nextRevision_.areas[i] = c.areas[i];
    nextLogicalCurrent_ = native && !c.areaCount && view.stride == Width &&
      view.data == reinterpret_cast<const uint8_t*>(logical_);
    asynchronous_ = field.owner != 0;
    composed_ = true;
    return Status::Ok;
  }
protected:
  Status drawPixelView(int x, int y, View view) override {
    if (direct_) return Status::Busy;
    if (!view.valid() || view.width > Width || view.height > Height ||
        !inside({x, y, int(view.width), int(view.height)}, Width, Height))
      return Status::InvalidArgument;
    if (composed_) {
      // NativeCanvas flushes the mapped view after the composition already
      // consumed it. This transaction cannot accept any further draw data.
      const auto* self = reinterpret_cast<const uint8_t*>(logical_ + size_t(y) * Width + size_t(x));
      return view.order == Order::Native && view.stride == Width && view.data == self
        ? Status::Ok : Status::InvalidArgument;
    }
    const auto status = materialize();
    if (status != Status::Ok) return status;
    const Rect written{x, y, int(view.width), int(view.height)};
    logicalDamage_.damage(written);
    const auto* own = reinterpret_cast<const uint8_t*>(logical_ + size_t(y) * Width + x);
    if (view.order == Order::Native && view.stride == Width && own == view.data) {
      dirty_ = true;
      return Status::Ok;
    }
    for (size_t row = 0; row < view.height; ++row) {
      const auto* source = view.data + row * view.stride * 2;
      auto* target = logical_ + (size_t(y) + row) * Width + size_t(x);
      if (source == reinterpret_cast<const uint8_t*>(target)) continue;
      if (view.order == Order::Native) memmove(target, source, view.width * 2);
      else for (size_t col = 0; col < view.width; ++col)
        target[col] = uint16_t(source[2 * col] << 8 | source[2 * col + 1]);
    }
    dirty_ = true;
    return Status::Ok;
  }
  Status drawFillRect(int x, int y, size_t width, size_t height, uint16_t color) override {
    if (composed_ || direct_ || width > Width || height > Height ||
        !inside({x, y, int(width), int(height)}, Width, Height)) return Status::InvalidArgument;
    const auto status = materialize();
    if (status != Status::Ok) return status;
    logicalDamage_.damage({x, y, int(width), int(height)});
    for (size_t row = 0; row < height; ++row)
      std::fill_n(logical_ + (size_t(y) + row) * Width + size_t(x), width, color);
    dirty_ = true;
    return Status::Ok;
  }
};
}  // namespace nice_gfx
#endif  // ESP32-P4 with MIPI DSI and PPA
