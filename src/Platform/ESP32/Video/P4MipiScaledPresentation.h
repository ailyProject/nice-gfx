#pragma once
#include "../../../Core/BuildConfig.h"

// Reusing scanout buffers depends on the full-frame DMA callback in the supported P4 SDKs.
#define NICE_GFX_P4_MIPI_SCALED_PRESENTATION_AVAILABLE NICE_GFX_P4_RENDER_SDK_SUPPORTED

#if NICE_GFX_P4_MIPI_SCALED_PRESENTATION_AVAILABLE
#include "Esp32Video.h"
#include <driver/ppa.h>
#include <esp_cache.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_ops.h>
#include <esp_private/esp_cache_private.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "../../../Display/NearestScanout.h"
#include "../Acceleration/P4Rgb565Scale.h"

namespace nice_gfx {

// Owns one MIPI panel. A landscape scene scales directly onto a landscape
// panel or rotates clockwise onto a portrait panel. Use one producer task
// for initialization, drawing and destruction. Stop using borrowed scene
// buffers before destruction. The application handles backlight and touch.
// AllowNearFit permits a centered output with a bounded total margin per axis.
// Use64BytePpaBursts lets a measured workload trade PPA throughput for shorter
// DMA bursts while sharing external memory with the renderer and panel scanout.
// SceneStride is the number of RGB565 pixels between source rows in memory.
template<class Panel, int SceneWidth, int SceneHeight, bool Threaded = true, bool TripleScanout = true, bool CollectPacing = false,
         bool AllowNearFit = false, int MaxMargin = 4, bool Use64BytePpaBursts = false,
         int SceneStride = SceneWidth>
class P4MipiScaledPresentation : private nice_gfx::Esp32Mipi {
  static constexpr int NativeWidth = Panel::NativeWidth;
  static constexpr int NativeHeight = Panel::NativeHeight;
  static constexpr bool RotateClockwise = NativeWidth <= NativeHeight || SceneWidth < SceneHeight;
  static constexpr int TargetWidth = RotateClockwise ? NativeHeight : NativeWidth;
  static constexpr int TargetHeight = RotateClockwise ? NativeWidth : NativeHeight;
  static constexpr size_t ScanBytes = NativeWidth * NativeHeight * sizeof(uint16_t);
  static constexpr size_t SceneBytes = size_t(SceneStride) * SceneHeight * sizeof(uint16_t);
  static constexpr uint32_t TimeoutUs = 250000;
  static constexpr int ScanCount = TripleScanout ? 3 : 2;
  static constexpr uint32_t ScanHistory = 32;
  static constexpr uint32_t PaceHistory = 384;  // More than five seconds of 60 Hz scanout.
  static constexpr bool ExactAspect = SceneWidth > 0 && SceneHeight > 0 &&
                                      TargetWidth * SceneHeight == TargetHeight * SceneWidth;
  static constexpr bool ExactScale = SceneWidth > 0 && TargetWidth * 16 % SceneWidth == 0;
  static constexpr bool ExactFit = ExactAspect && ExactScale;
  // 1.5x yields 801 samples from 534 columns. A CPU scale samples the
  // complete scene into 800 columns without cropping or leaving a margin.
  static constexpr bool UseSoftwareFit = AllowNearFit && NativeWidth == 480 && NativeHeight == 800 && SceneWidth == 534 && SceneHeight == 320;
  // SRM truncates each scaled extent to whole pixels before rotation.
  static constexpr int ScaleX16 = SceneWidth > 0 ? (TargetWidth * 16 + 15) / SceneWidth : 0;
  static constexpr int ScaleY16 = SceneHeight > 0 ? (TargetHeight * 16 + 15) / SceneHeight : 0;
  static constexpr int ScaledWidth = SceneWidth * ScaleX16 / 16;
  static constexpr int ScaledHeight = SceneHeight * ScaleY16 / 16;
  static constexpr int OutputWidth = RotateClockwise ? ScaledHeight : ScaledWidth;
  static constexpr int OutputHeight = RotateClockwise ? ScaledWidth : ScaledHeight;
  static constexpr int OffsetX = (NativeWidth - OutputWidth) / 2;
  static constexpr int OffsetY = (NativeHeight - OutputHeight) / 2;
  static constexpr bool HasMargins = !ExactFit && !UseSoftwareFit &&
                                     (OutputWidth != NativeWidth || OutputHeight != NativeHeight);
  static_assert(SceneWidth > 0 && SceneHeight > 0, "The scene dimensions must be positive");
  static_assert(SceneStride >= SceneWidth, "The scene stride must include every visible pixel in a row");
  static_assert(AllowNearFit || ExactAspect,
                "The scene must have the landscape aspect ratio of the panel");
  static_assert(AllowNearFit || ExactScale,
                "The PPA scale must be exactly representable in sixteenths");
  static_assert(!AllowNearFit || ExactFit || UseSoftwareFit ||
                    (ScaleX16 > 0 && ScaleX16 < 256 * 16 && ScaleY16 > 0 && ScaleY16 < 256 * 16 &&
                     OutputWidth <= NativeWidth && OutputHeight <= NativeHeight &&
                     NativeWidth - OutputWidth <= MaxMargin && NativeHeight - OutputHeight <= MaxMargin),
                "The quantized PPA viewport must fit within the configured panel margin");

 public:
  using Status = nice_gfx::Status;
  static constexpr int InputStride = SceneStride;
  static constexpr int ContentWidth = UseSoftwareFit ? TargetWidth : ScaledWidth;
  static constexpr int ContentHeight = UseSoftwareFit ? TargetHeight : ScaledHeight;

  struct Stats {
    uint32_t submitted = 0;
    uint32_t presented = 0;
    uint32_t vsync = 0;
    uint32_t twoEventFlips = 0;
    uint32_t straddledPublishes = 0;
    uint64_t ppaMicros = 0;
    uint64_t flipMicros = 0;
    unsigned internalBuffers = 0;
  };

  struct Pacing {
    uint32_t samples = 0;
    uint32_t oneMiss = 0;
    uint32_t multiMiss = 0;
    uint32_t missedRefreshes = 0;
    uint32_t maxGapUs = 0;
    uint32_t p95GapUs = 0;
    uint32_t p99GapUs = 0;
    uint32_t samplesLost = 0;
    uint32_t inputLate = 0;
    uint32_t scaleLate = 0;
    uint32_t publishLate = 0;
    uint32_t uncertain = 0;
    uint64_t totalGapUs = 0;
  };

  P4MipiScaledPresentation() : P4MipiScaledPresentation(configuration()) {}
  ~P4MipiScaledPresentation() override { releaseResources(); }

  Status begin() override {
    if (status_ != Status::NotInitialized) return status_;
    const Status display = nice_gfx::Esp32Mipi::begin();
    if (display != Status::Ok) return status_ = display;

    void* frames[ScanCount]{};
    esp_err_t mapped;
    if constexpr (TripleScanout) {
      mapped = esp_lcd_dpi_panel_get_frame_buffer(panel_, ScanCount, &frames[0], &frames[1],
                                                  &frames[2]);
    } else {
      mapped = esp_lcd_dpi_panel_get_frame_buffer(panel_, ScanCount, &frames[0], &frames[1]);
    }
    if (mapped != ESP_OK) return setupFailed(Status::IoError);
    size_t alignment = 0;
    if (esp_cache_get_alignment(MALLOC_CAP_SPIRAM, &alignment) != ESP_OK || !alignment ||
        ScanBytes % alignment) {
      return setupFailed(Status::Unsupported);
    }
    for (int i = 0; i < ScanCount; ++i) {
      if (!frames[i] || uintptr_t(frames[i]) % alignment) return setupFailed(Status::Unsupported);
      for (int j = 0; j < i; ++j) {
        if (frames[i] == frames[j]) return setupFailed(Status::IoError);
      }
      scan_[i] = static_cast<uint16_t*>(frames[i]);
    }

    if constexpr (!UseSoftwareFit) {
      ppa_client_config_t client{};
      client.oper_type = PPA_OPERATION_SRM;
      if constexpr (Use64BytePpaBursts) client.data_burst_length = PPA_DATA_BURST_LENGTH_64;
      if (const auto error = ppa_register_client(&client, &ppa_); error != ESP_OK) {
        return setupFailed(error == ESP_ERR_NO_MEM ? Status::NoMemory : Status::IoError);
      }
      ppa_event_callbacks_t ppaEvents{};
      ppaEvents.on_trans_done = ppaFinished;
      if (ppa_client_register_event_callbacks(ppa_, &ppaEvents) != ESP_OK) {
        return setupFailed(Status::IoError);
      }
    }
    const size_t bytes = (SceneBytes + alignment - 1) / alignment * alignment;
    constexpr uint32_t InternalDma = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT;
    constexpr size_t InternalReserve = 112 * 1024;
    for (auto& scene : scene_) {
      if (heap_caps_get_free_size(InternalDma) >= bytes + InternalReserve) {
        scene = static_cast<uint16_t*>(heap_caps_aligned_alloc(alignment, bytes, InternalDma));
      }
      if (scene) {
        ++stats_.internalBuffers;
      } else {
        scene = static_cast<uint16_t*>(heap_caps_aligned_alloc(
            alignment, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      }
      if (!scene) return setupFailed(Status::NoMemory);
    }

    // Hand off callbacks without a transient combination of a base callback
    // and our context, or vice versa. begin(), poll() and submit() stay on the
    // Arduino loop task, which also initializes the SDK's DMA interrupt.
    esp_lcd_dpi_panel_event_callbacks_t events{};
    if (esp_lcd_dpi_panel_register_event_callbacks(panel_, &events, this) != ESP_OK) {
      return setupFailed(Status::IoError);
    }
    events.on_frame_buf_complete = scanRestarted;
    events.on_vsync = verticalSync;
    if (esp_lcd_dpi_panel_register_event_callbacks(panel_, &events, this) != ESP_OK) {
      return setupFailed(Status::IoError);
    }
    if constexpr (Threaded) {
      gate_ = xSemaphoreCreateMutex();
      sceneReady_ = xSemaphoreCreateBinary();
      if (!gate_ || !sceneReady_) return setupFailed(Status::NoMemory);
      TaskHandle_t task = nullptr;
      // Keep DMA completion and publication on the same pinned core whenever
      // the SDK allocated its interrupt there. Preempt the renderer only to
      // dispatch a ready image or retire a completed transfer.
      if (xTaskCreatePinnedToCore(run, "gfx-present", 3072, this,
                                  uxTaskPriorityGet(nullptr) + 1, &task,
                                  xPortGetCoreID()) != pdPASS) {
        return setupFailed(Status::NoMemory);
      }
      worker_.store(task, std::memory_order_release);
    }
    return status_ = Status::Ok;
  }

  // Returns an RGB565 scene with SceneWidth visible pixels per row and an
  // InputStride-pixel memory stride, or nullptr while the scene queue is full.
  // The caller owns the scene until submit or cancel.
  uint16_t* acquire() {
    poll();
    const Guard guard(*this, 0);
    if (!guard) return nullptr;
    if (status_ != Status::Ok || drawing_ >= 0 || queued_ >= 0) return nullptr;
    drawing_ = source_ == 0 ? 1 : 0;
    return scene_[drawing_];
  }

  // The renderer is the sole scene producer. After a busy acquire, sleep
  // until the queued scene enters PPA, or until the caller's next loop tick.
  bool waitForScene(TickType_t maxTicks) {
    if constexpr (Threaded) {
      if (!sceneReady_) return false;
      {
        const Guard guard(*this);
        if (status_ != Status::Ok || drawing_ >= 0) return false;
        if (queued_ < 0) return true;
        if (!maxTicks) return false;
        // A completion can coincide with a previous timeout. Drain that
        // signal under the same mutex that protects the scene state.
        xSemaphoreTake(sceneReady_, 0);
        sceneWaiter_ = true;
      }
      xSemaphoreTake(sceneReady_, maxTicks);
      const Guard guard(*this);
      sceneWaiter_ = false;
      return status_ == Status::Ok && drawing_ < 0 && queued_ < 0;
    }
    return false;
  }

  void cancel() {
    const Guard guard(*this);
    drawing_ = -1;
  }

  Status submit() {
    {
      const Guard guard(*this);
      if (status_ != Status::Ok) return status_;
      if (drawing_ < 0 || queued_ >= 0) return Status::InvalidArgument;
      queued_ = drawing_;
      if constexpr (CollectPacing) {
        trace_.queuedAt_ = micros32();
      }
      drawing_ = -1;
      ++stats_.submitted;
    }
    if constexpr (Threaded) {
      xTaskNotifyGive(worker_.load(std::memory_order_acquire));
    } else {
      pump();
    }
    return status_;
  }

  void poll() {
    if constexpr (!Threaded) pump();
  }

  Status status() const { return status_.load(std::memory_order_relaxed); }

  bool presentedTimestamp(uint32_t sequence, uint32_t& stamp) const {
    if constexpr (CollectPacing) {
      const Guard guard(*this);
      const uint32_t age = stats_.presented - sequence;
      if (!sequence || age >= PaceHistory) return false;
      const auto& sample = trace_.pace_[(trace_.paceHead_ + PaceHistory - age) % PaceHistory];
      if (!sample.stamped) return false;
      stamp = sample.stamp;
      return true;
    }
    return false;
  }

  uint32_t scanCount() const { return scanSequence_.load(std::memory_order_acquire); }

  uint32_t scanPeriodUs() const {
    const uint32_t last = scanCount();
    uint32_t a = 0, b = 0;
    return last >= 9 && scanTimestamp(last, b) && scanTimestamp(last - 8, a) ? (b - a) / 8 : 0;
  }

  // Snapshot a retired scanout with the producer paused after its submission.
  bool copyPresentedLandscape(uint32_t sequence, uint16_t* dst, size_t pixels) const {
    const Guard guard(*this);
    if (!dst || pixels < ScanBytes / 2 || !sequence || sequence != stats_.presented ||
        sequence != stats_.submitted || status_ != Status::Ok) return false;
    const auto* native = scan_[front_];
    if (esp_cache_msync(scan_[front_], ScanBytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C) != ESP_OK) return false;
    if constexpr (RotateClockwise) {
      for (int x = 0; x < NativeHeight; ++x)
        for (int y = 0; y < NativeWidth; ++y)
          dst[y * NativeHeight + x] = native[x * NativeWidth + NativeWidth - 1 - y];
    } else {
      std::copy_n(native, ScanBytes / sizeof(uint16_t), dst);
    }
    return true;
  }

  Stats stats() const {
    const Guard guard(*this);
    Stats current = stats_;
    current.vsync = vsync_.load(std::memory_order_relaxed);
    return current;
  }

  // Use the same starting and ending presented counters as the FPS window.
  // Omit the opening interval because it may start before the measurement window.
  // Returns an empty result unless CollectPacing is enabled.
  Pacing pacingSince(uint32_t firstPresented, uint32_t lastPresented) const {
    if constexpr (CollectPacing) {
      Pacing pacing;
      uint32_t gaps[PaceHistory];
      {
        const Guard guard(*this);
        const uint32_t count = lastPresented - firstPresented;
        if (count <= 1) return pacing;
        const uint32_t age = stats_.presented - lastPresented;
        const uint32_t available = age < PaceHistory ? PaceHistory - age : 0;
        const uint32_t retained = std::min(count - 1, available);
        pacing.samplesLost = count - 1 - retained;
        for (uint32_t i = retained; i > 0; --i) {
          const auto& sample = trace_.pace_[(trace_.paceHead_ + PaceHistory - age - (i - 1)) % PaceHistory];
          if (!sample.scans) {
            ++pacing.samplesLost;
            continue;
          }
          gaps[pacing.samples++] = sample.gapUs;
          pacing.totalGapUs += sample.gapUs;
          pacing.maxGapUs = std::max(pacing.maxGapUs, sample.gapUs);
          pacing.oneMiss += sample.scans == 2;
          pacing.multiMiss += sample.scans > 2;
          pacing.missedRefreshes += sample.scans - 1;
          pacing.inputLate += sample.cause == GapCause::Input;
          pacing.scaleLate += sample.cause == GapCause::Scale;
          pacing.publishLate += sample.cause == GapCause::Publish;
          pacing.uncertain += sample.uncertain;
        }
      }
      if (pacing.samples) {
        std::sort(gaps, gaps + pacing.samples);
        pacing.p95GapUs = gaps[(95 * pacing.samples + 99) / 100 - 1];
        pacing.p99GapUs = gaps[(99 * pacing.samples + 99) / 100 - 1];
      }
      return pacing;
    }
    return {};
  }

 private:
  explicit P4MipiScaledPresentation(const nice_gfx::MipiConfig &config)
      : nice_gfx::Esp32Mipi(config) {
    if (config.dpi.video_timing.h_size != NativeWidth || config.dpi.video_timing.v_size != NativeHeight)
      status_ = Status::InvalidArgument;
  }
  using nice_gfx::Esp32Mipi::poll;
  bool ownsTripleScanout() const override { return TripleScanout; }
  enum class GapCause : uint8_t { None, Input, Scale, Publish };
  struct PaceSample {
    uint32_t gapUs = 0, stamp = 0;
    bool stamped = false;
    uint16_t scans = 0;
    GapCause cause = GapCause::None;
    bool uncertain = false;
  };

  struct FrameTiming {
    uint32_t submittedAt = 0;
    uint32_t scaledAt = 0;
  };

  class Guard {
   public:
    explicit Guard(const P4MipiScaledPresentation& presenter, TickType_t wait = portMAX_DELAY) {
      if constexpr (Threaded) {
        if (presenter.gate_) {
          held_ = xSemaphoreTake(presenter.gate_, wait) == pdTRUE;
          if (held_) gate_ = presenter.gate_;
        }
      }
    }
    ~Guard() { if (gate_) xSemaphoreGive(gate_); }
    explicit operator bool() const { return held_; }

   private:
    SemaphoreHandle_t gate_ = nullptr;
    bool held_ = true;
  };

  static void run(void* context) {
    auto& self = *static_cast<P4MipiScaledPresentation*>(context);
    for (;;) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
      const Guard guard(self);
      if (self.stopWorker_) break;
      self.pump();
    }
    // The guard has released the mutex. No access to self after this store.
    self.worker_.store(nullptr, std::memory_order_release);
    vTaskDelete(nullptr);
  }

  bool IRAM_ATTR notifyWorkerFromIsr() {
    if constexpr (Threaded) {
      if (TaskHandle_t task = worker_.load(std::memory_order_acquire)) {
        BaseType_t woken = pdFALSE;
        vTaskNotifyGiveFromISR(task, &woken);
        return woken == pdTRUE;
      }
    }
    return false;
  }

  void wakeSceneWaiter() {
    if constexpr (Threaded) {
      if (sceneWaiter_) {
        sceneWaiter_ = false;
        xSemaphoreGive(sceneReady_);
      }
    }
  }

  void failTransfer() {
    status_ = Status::IoError;
    wakeSceneWaiter();
  }

  void pump() {
    if (status_ != Status::Ok) return;
    const uint32_t now = micros32();
    if (flipTarget_ >= 0 &&
        scanSequence_.load(std::memory_order_acquire) - flipBaseline_ >= flipEvents_) {
      // The SDK restarted DMA from the newly submitted buffer. Only now is
      // the previous front safe to write again.
      front_ = flipTarget_;
      flipTarget_ = -1;
      ++stats_.presented;
      if constexpr (CollectPacing) {
        recordPacing();
      }
      stats_.flipMicros += now - flipAt_;
    } else if (flipTarget_ >= 0 && now - flipAt_ > TimeoutUs) {
      failTransfer();
      return;
    }

    if (source_ >= 0) {
      if (!ppaDone_.load(std::memory_order_acquire)) {
        if (now - ppaAt_ > TimeoutUs) failTransfer();
        return;
      }
      source_ = -1;
      const uint32_t scaledAt = ppaDoneAt_.load(std::memory_order_relaxed);
      stats_.ppaMicros += scaledAt - ppaAt_;
      if constexpr (CollectPacing) {
        trace_.readyTiming_ = {trace_.ppaSubmittedAt_, scaledAt};
      }
      readyTarget_ = ppaTarget_;
      ppaTarget_ = -1;
    }

    if (readyTarget_ >= 0 && flipTarget_ < 0) publish();
    if (status_ != Status::Ok || queued_ < 0 || readyTarget_ >= 0) return;
    for (int target = 0; target < ScanCount; ++target) {
      if (target == front_ || target == flipTarget_) continue;
      if constexpr (UseSoftwareFit) {
        scaleToScanout(target);
        if (readyTarget_ >= 0 && flipTarget_ < 0) publish();
      } else {
        startPpa(target);
      }
      break;
    }
  }

  static nice_gfx::MipiConfig configuration() {
    auto config = Panel::configuration();
    config.dpi.num_fbs = ScanCount;
    config.frameAtomic = false;
    config.useFramebuffer = false;
    config.usePpa = false;
    return config;
  }

  Status setupFailed(Status status) {
    releaseResources();
    return status_ = status;
  }

  void releaseResources() {
    {
      const Guard guard(*this);
      status_ = Status::NotInitialized;  // Prevent pump() from starting more work.
    }
    // The PPA writes into SDK scanout buffers. Both PPA and panel callbacks
    // can signal the worker, so keep its handle valid until both have stopped.
    if (ppa_) {
      while (source_ >= 0 && !ppaDone_.load(std::memory_order_acquire)) vTaskDelay(1);
      while (ppa_unregister_client(ppa_) == ESP_ERR_INVALID_STATE) vTaskDelay(1);
      ppa_ = nullptr;
    }
    nice_gfx::Esp32Mipi::end();
    if constexpr (Threaded) {
      if (TaskHandle_t task = worker_.load(std::memory_order_acquire)) {
        {
          const Guard guard(*this);
          stopWorker_ = true;
          xTaskNotifyGive(task);
        }
        while (worker_.load(std::memory_order_acquire)) vTaskDelay(1);
      }
    }
    if (sceneReady_) {
      vSemaphoreDelete(sceneReady_);
      sceneReady_ = nullptr;
    }
    if (gate_) {
      vSemaphoreDelete(gate_);
      gate_ = nullptr;
    }
    for (auto& scene : scene_) {
      heap_caps_free(scene);
      scene = nullptr;
    }
  }

  static uint32_t IRAM_ATTR micros32() { return uint32_t(esp_timer_get_time()); }

  static bool IRAM_ATTR ppaFinished(ppa_client_handle_t, ppa_event_data_t*, void* context) {
    auto& self = *static_cast<P4MipiScaledPresentation*>(context);
    self.ppaDoneAt_.store(micros32(), std::memory_order_relaxed);
    self.ppaDone_.store(true, std::memory_order_release);
    return self.notifyWorkerFromIsr();
  }

  static bool IRAM_ATTR scanRestarted(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*,
                                    void* context) {
    auto& self = *static_cast<P4MipiScaledPresentation*>(context);
    const int core = xPortGetCoreID();
    const int previous = self.scanCore_.load(std::memory_order_relaxed);
    if (previous == -1) self.scanCore_.store(core, std::memory_order_relaxed);
    else if (previous != core) self.scanCore_.store(-2, std::memory_order_relaxed);
    if constexpr (CollectPacing) {
      // Exactly one DMA completion ISR writes this ring. The release on the
      // sequence publishes the timestamp to the worker on either core.
      const uint32_t scan = self.scanSequence_.load(std::memory_order_relaxed) + 1;
      self.trace_.scanAt_[scan % ScanHistory].store(micros32(), std::memory_order_relaxed);
      self.scanSequence_.store(scan, std::memory_order_release);
    } else {
      self.scanSequence_.fetch_add(1, std::memory_order_release);
    }
    return self.notifyWorkerFromIsr();
  }

  static bool IRAM_ATTR verticalSync(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*,
                                   void* context) {
    auto& self = *static_cast<P4MipiScaledPresentation*>(context);
    self.vsync_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }

  bool scanTimestamp(uint32_t scan, uint32_t& microsAtScan) const {
    if constexpr (CollectPacing) {
      // At ScanHistory-1 another ISR could already be writing over this slot
      // before publishing its new sequence. Check on both sides of the read.
      if (scanSequence_.load(std::memory_order_acquire) - scan >= ScanHistory - 1) return false;
      microsAtScan = trace_.scanAt_[scan % ScanHistory].load(std::memory_order_relaxed);
      return scanSequence_.load(std::memory_order_acquire) - scan < ScanHistory - 1;
    }
    return false;
  }

  void recordPacing() {
    if constexpr (CollectPacing) {
      trace_.paceHead_ = (trace_.paceHead_ + 1) % PaceHistory;
      auto& out = trace_.pace_[trace_.paceHead_];
      out = {};
      const uint32_t scan = flipBaseline_ + flipEvents_;
      uint32_t at = 0;
      const bool stamped = scanTimestamp(scan, at);
      out.stamp = at;
      out.stamped = stamped;
      const uint32_t scans = scan - trace_.lastPresentScan_;
      if (stamped && trace_.lastPresentStamped_ && scans) {
        out.gapUs = at - trace_.lastPresentAt_;
        out.scans = uint16_t(std::min(scans, uint32_t(UINT16_MAX)));
        out.uncertain = trace_.flipUncertain_ || trace_.lastPresentUncertain_;
        if (scans > 1 && !out.uncertain) {
          uint32_t firstMissAt = 0;
          if (!scanTimestamp(trace_.lastPresentScan_ + 1, firstMissAt)) {
            out.uncertain = true;
          } else if (int32_t(trace_.flipTiming_.submittedAt - firstMissAt) >= 0) {
            out.cause = GapCause::Input;
          } else if (int32_t(trace_.flipTiming_.scaledAt - firstMissAt) >= 0) {
            out.cause = GapCause::Scale;
          } else {
            out.cause = GapCause::Publish;
          }
        }
      }
      trace_.lastPresentStamped_ = stamped;
      trace_.lastPresentUncertain_ = trace_.flipUncertain_;
      trace_.lastPresentScan_ = scan;
      trace_.lastPresentAt_ = at;
    }
  }

  void scaleToScanout(int target) {
    auto* const scanout = scan_[target];
    detail::nearestRotatedScanout<SceneWidth,SceneHeight,SceneStride,NativeHeight,NativeWidth>(
        scene_[queued_],scanout);
    if (esp_cache_msync(scanout,ScanBytes,ESP_CACHE_MSYNC_FLAG_DIR_C2M) != ESP_OK) {
      failTransfer();
      return;
    }
    if constexpr (CollectPacing) trace_.readyTiming_ = {trace_.queuedAt_,micros32()};
    queued_ = -1;
    readyTarget_ = target;
    wakeSceneWaiter();
  }

  void startPpa(int target) {
    if constexpr (HasMargins) {
      const unsigned bit = 1u << target;
      if (!(margins_.initialized & bit)) {
        // The target is off-screen and ours. Initialize its black border
        // before the PPA invalidates the cache and writes the centered image.
        std::fill_n(scan_[target], ScanBytes / sizeof(uint16_t), uint16_t{0});
        if (esp_cache_msync(scan_[target], ScanBytes,
                            ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_INVALIDATE) != ESP_OK) {
          failTransfer();
          return;
        }
        margins_.initialized |= bit;
      }
    }
    auto op = rgb565Scale(scene_[queued_], SceneStride, SceneWidth, SceneHeight,
        scan_[target], ScanBytes, NativeWidth, NativeHeight, float(ScaleX16) / 16,
        float(ScaleY16) / 16, RotateClockwise ? PPA_SRM_ROTATION_ANGLE_270 : PPA_SRM_ROTATION_ANGLE_0, OffsetX, OffsetY);
    op.mode = PPA_TRANS_MODE_NON_BLOCKING;
    op.user_data = this;

    ppaDone_.store(false, std::memory_order_relaxed);
    ppaAt_ = micros32();
    if (ppa_do_scale_rotate_mirror(ppa_, &op) != ESP_OK) {
      failTransfer();
      return;
    }
    source_ = queued_;
    ppaTarget_ = target;
    if constexpr (CollectPacing) {
      trace_.ppaSubmittedAt_ = trace_.queuedAt_;
    }
    queued_ = -1;
    wakeSceneWaiter();
  }

  void publish() {
    // The target is already coherent after PPA or the software writeback.
    // The SDK selects the entire buffer from the pointer. Passing one valid
    // line avoids a redundant cache scan of every row.
    flipAt_ = micros32();
    const int core = xTaskGetCoreID(nullptr);
    const int interruptCore = scanCore_.load(std::memory_order_acquire);
    uint32_t beforeSubmit = 0;
    if constexpr (CollectPacing) beforeSubmit = scanSequence_.load(std::memory_order_acquire);
    if (esp_lcd_panel_draw_bitmap(panel_, 0, 0, NativeWidth, 1, scan_[readyTarget_]) != ESP_OK) {
      failTransfer();
      return;
    }
    // On the same pinned core the task cannot run between the ISR's buffer
    // selection and the completion callback. Other-core IRQs require two
    // callbacks so an in-flight callback for the old selection cannot retire it.
    flipEvents_ = core >= 0 && core == xPortGetCoreID() && core == xTaskGetCoreID(nullptr) &&
                          core == interruptCore && scanCore_.load(std::memory_order_acquire) == core
                      ? 1 : 2;
    if (flipEvents_ == 2) ++stats_.twoEventFlips;
    flipBaseline_ = scanSequence_.load(std::memory_order_acquire);
    if constexpr (CollectPacing) {
      const bool straddled = beforeSubmit != flipBaseline_;
      stats_.straddledPublishes += straddled;
      trace_.flipUncertain_ = straddled || flipEvents_ != 1;
      trace_.flipTiming_ = trace_.readyTiming_;
    }
    flipTarget_ = readyTarget_;
    readyTarget_ = -1;
  }

  std::atomic<Status> status_{Status::NotInitialized};
  SemaphoreHandle_t gate_ = nullptr;
  SemaphoreHandle_t sceneReady_ = nullptr;
  bool sceneWaiter_ = false;
  bool stopWorker_ = false;  // Protected by gate_.
  std::atomic<TaskHandle_t> worker_{nullptr};
  ppa_client_handle_t ppa_ = nullptr;
  uint16_t* scan_[ScanCount]{};
  uint16_t* scene_[2]{};
  int front_ = 0;
  int drawing_ = -1;
  int queued_ = -1;
  int source_ = -1;
  int ppaTarget_ = -1;
  int readyTarget_ = -1;
  int flipTarget_ = -1;
  uint32_t flipBaseline_ = 0;
  uint32_t flipEvents_ = 0;
  uint32_t flipAt_ = 0;
  uint32_t ppaAt_ = 0;
  std::atomic<bool> ppaDone_{false};
  std::atomic<uint32_t> ppaDoneAt_{0};
  std::atomic<int> scanCore_{-1};
  std::atomic<uint32_t> scanSequence_{0};
  std::atomic<uint32_t> vsync_{0};
  struct PacingState {
    std::atomic<uint32_t> scanAt_[ScanHistory]{};
    PaceSample pace_[PaceHistory]{};
    uint32_t paceHead_ = 0;
    uint32_t queuedAt_ = 0;
    uint32_t ppaSubmittedAt_ = 0;
    uint32_t lastPresentAt_ = 0;
    uint32_t lastPresentScan_ = 0;
    FrameTiming readyTiming_{};
    FrameTiming flipTiming_{};
    bool flipUncertain_ = false;
    bool lastPresentStamped_ = false;
    bool lastPresentUncertain_ = false;
  };
  struct NoPacingState {};
  std::conditional_t<CollectPacing, PacingState, NoPacingState> trace_{};
  struct MarginState { unsigned initialized = 0; };
  struct NoMarginState {};
  std::conditional_t<HasMargins, MarginState, NoMarginState> margins_{};
  Stats stats_{};
};

}  // namespace nice_gfx

#endif  // NICE_GFX_P4_MIPI_SCALED_PRESENTATION_AVAILABLE
