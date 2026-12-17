#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include "../../../Drivers/Touch/TouchFrameQueue.h"

namespace nice_gfx {
// Start, stop and consume samples on the owning task. Only the worker reads
// the controller while polling is active. Destroying this object joins it.
template<class Source>
class BufferedTouchFrames : public Source {
 public:
  using Source::Source;
  using Frame=typename Source::Frame;
  using Queue=TouchFrameQueue<Frame,Source::Width,Source::Height>;
  struct PollStats { uint32_t polls=0,maxGapMs=0; size_t queued=0,peakQueued=0; uint32_t overflows=0; };
  BufferedTouchFrames(const BufferedTouchFrames&)=delete;
  BufferedTouchFrames& operator=(const BufferedTouchFrames&)=delete;
  ~BufferedTouchFrames() {endPolling();}

  bool beginPolling(uint32_t intervalMs=5, BaseType_t core=tskNO_AFFINITY, UBaseType_t priority=3) {
    if (task_) return true;
    if (!intervalMs || priority>=configMAX_PRIORITIES ||
        (core!=tskNO_AFFINITY && (core<0 || core>=portNUM_PROCESSORS))) return false;
    stop_=xSemaphoreCreateBinary();
    if (!stop_) return false;
    done_=xSemaphoreCreateBinary();
    if (!done_) {vSemaphoreDelete(stop_); stop_=nullptr; return false;}
    interval_=pdMS_TO_TICKS(intervalMs);
    if (!interval_) interval_=1;
    lastPoll_=::millis();
    if (xTaskCreatePinnedToCore(run,"gfx-touch",4096,this,priority,&task_,core)==pdPASS) return true;
    vSemaphoreDelete(done_); vSemaphoreDelete(stop_);
    done_=stop_=nullptr; task_=nullptr;
    return false;
  }
  void endPolling() {
    if (!task_) return;
    xSemaphoreGive(stop_);
    xSemaphoreTake(done_,portMAX_DELAY);
    vSemaphoreDelete(done_);
    vSemaphoreDelete(stop_);
    task_=nullptr; done_=stop_=nullptr;
    queue_.reset(); delivered_={}; deliveredStatus_=Status::Ok;
    faulting_=false; stats_={};
  }
  bool getTouchFrame(Frame &out,uint16_t width,uint16_t height,bool latestMotion=false) {
    if (!task_) return Source::getTouchFrame(out,width,height);
    if (width!=Source::Width || height!=Source::Height) {
      deliveredStatus_=Status::InvalidArgument;
      return false;
    }
    typename Queue::Sample sample;
    takeSample(sample,latestMotion);
    out=delivered_;
    return deliveredStatus_==Status::Ok && out.count!=0;
  }
  bool takeSample(typename Queue::Sample &sample,bool latestMotion=false) {
    portENTER_CRITICAL(&mux_);
    const bool changed=latestMotion?queue_.popLatestMotion(sample):queue_.pop(sample);
    portEXIT_CRITICAL(&mux_);
    if (changed) {delivered_=sample.frame; deliveredStatus_=sample.status;}
    return changed;
  }
  Status status() const {return task_?deliveredStatus_:Source::status();}
  void discardPendingGesture() {
    if (!task_) return;
    portENTER_CRITICAL(&mux_);
    queue_.discardPendingGesture();
    portEXIT_CRITICAL(&mux_);
    delivered_={}; deliveredStatus_=Status::Ok;
  }
  PollStats pollStats() {
    portENTER_CRITICAL(&mux_);
    auto result=stats_;
    result.queued=queue_.depth(); result.peakQueued=queue_.peak(); result.overflows=queue_.overflows();
    portEXIT_CRITICAL(&mux_);
    return result;
  }
 private:
  TaskHandle_t task_=nullptr;
  SemaphoreHandle_t stop_=nullptr, done_=nullptr;
  TickType_t interval_=1;
  portMUX_TYPE mux_=portMUX_INITIALIZER_UNLOCKED;
  Queue queue_;
  Frame delivered_{};
  Status deliveredStatus_=Status::Ok;
  PollStats stats_;
  uint32_t lastPoll_=0, faultAt_=0;
  bool faulting_=false;

  static void run(void *arg) {
    auto &self=*static_cast<BufferedTouchFrames*>(arg);
    do {
      self.poll();
    } while (xSemaphoreTake(self.stop_,self.interval_)!=pdTRUE);
    xSemaphoreGive(self.done_);
    vTaskDelete(nullptr);
  }
  void poll() {
    const uint32_t now=::millis();
    Frame frame{};
    Source::getTouchFrame(frame,Source::Width,Source::Height);
    const auto state=Source::status();
    bool publish=frame.ready || !Frame::ExplicitRelease;
    if (state!=Status::Ok) {
      if (!faulting_) {faulting_=true; faultAt_=now;}
      publish=uint32_t(now-faultAt_)>=30;
      frame={};
    } else faulting_=false;
    portENTER_CRITICAL(&mux_);
    ++stats_.polls;
    const uint32_t gap=now-lastPoll_;
    if (gap>stats_.maxGapMs) stats_.maxGapMs=gap;
    lastPoll_=now;
    if (publish) queue_.publish(frame,state,now);
    portEXIT_CRITICAL(&mux_);
  }
};
} // namespace nice_gfx
#endif
