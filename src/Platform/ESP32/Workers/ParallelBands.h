#pragma once

#include <algorithm>
#include <cstdint>

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

namespace nice_gfx {

// Draw two adjacent bands on an ESP32's two cores, then join before returning.
// Use from one pinned task. A callback may read shared input but must write
// only to its assigned half-open range. It must not throw or call back into
// this worker. Without a worker, the entire range runs on the calling core.
class ParallelBands {
 public:
  using Draw = void (*)(void*, int, int);

  ParallelBands() = default;
  ParallelBands(const ParallelBands&) = delete;
  ParallelBands& operator=(const ParallelBands&) = delete;

  ~ParallelBands() {
    if (!task_) return;
    work_.draw = nullptr;
    xTaskNotifyGive(task_);
    xSemaphoreTake(done_, portMAX_DELAY);
    vSemaphoreDelete(done_);
  }

  bool begin(uint32_t stackBytes = 4096) {
#if configNUMBER_OF_CORES > 1
    if (task_) return true;
    done_ = xSemaphoreCreateBinary();
    if (!done_) return false;
    if (xTaskCreatePinnedToCore(worker, "game-bands", stackBytes, this,
                               uxTaskPriorityGet(nullptr), &task_, 1 - xPortGetCoreID()) == pdPASS)
      return true;
    vSemaphoreDelete(done_);
    done_ = nullptr;
#endif
    return false;
  }

  // Keep seam adjustments aligned to the caller's sample or cache-line size.
  // A different range or split starts a fresh timing history.
  // A zero alignment uses the specified split without changing the timing history.
  void run(Draw draw, void* context, int split, int end, int alignment) {
    if (end <= 0) return;
    if (!task_ || split <= 0 || split >= end) {
      draw(context, 0, end);
      return;
    }
    const bool adapt = alignment > 0;
    alignment = std::min(alignment, end);
    if (adapt && (end_ != end || split_ != split || alignment_ != alignment)) {
      end_ = end;
      split_ = split;
      alignment_ = alignment;
      offset_ = previousDirection_ = 0;
    }
    const int seam = adapt ? split + offset_ : split;
    const uint32_t started = micros32();
    work_ = {draw, context, seam, started, 0};
    xTaskNotifyGive(task_);
    draw(context, seam, end);
    const uint32_t rightElapsed = micros32() - started;
    xSemaphoreTake(done_, portMAX_DELAY);
    if (!adapt) return;

    constexpr int ThresholdUs = 900;
    const int difference = int(rightElapsed) - int(work_.elapsed);
    const int direction = difference > ThresholdUs ? 1 : difference < -ThresholdUs ? -1 : 0;
    if (direction && direction == previousDirection_) {
      const int minBlocks = -std::min(2, (split - 1) / alignment);
      const int maxBlocks = std::min(2, (end - split - 1) / alignment);
      offset_ = std::clamp(offset_ / alignment + direction, minBlocks, maxBlocks) * alignment;
      previousDirection_ = 0;
    } else {
      previousDirection_ = direction;
    }
  }

 private:
  struct Work {
    Draw draw;
    void* context;
    int end;
    uint32_t started, elapsed;
  } work_{};

  static uint32_t micros32() { return uint32_t(esp_timer_get_time()); }

  static void worker(void* context) {
    auto& self = *static_cast<ParallelBands*>(context);
    const SemaphoreHandle_t done = self.done_;
    for (;;) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      if (!self.work_.draw) break;
      self.work_.draw(self.work_.context, 0, self.work_.end);
      self.work_.elapsed = micros32() - self.work_.started;
      xSemaphoreGive(done);
    }
    xSemaphoreGive(done);
    vTaskDelete(nullptr);
  }

  SemaphoreHandle_t done_ = nullptr;
  TaskHandle_t task_ = nullptr;
  int end_ = 0, split_ = 0, alignment_ = 0;
  int offset_ = 0, previousDirection_ = 0;
};

}  // namespace nice_gfx
