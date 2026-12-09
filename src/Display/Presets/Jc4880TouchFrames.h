#pragma once
#include "../../Drivers/Touch/GT911.h"
#include "BoardCatalog.h"
#include "LandscapeViewports.h"

#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace nice_gfx {
// GT911 reports up to five stable tracking IDs. A not-ready report preserves
// its last complete frame; a ready report with zero contacts is an actual up.
// Consume and ACK exactly one report for joystick and buttons together.
class Jc4880TouchFrames : public nice_gfx::Gt911 {
 public:
  using Contact = nice_gfx::Gt911::Contact;
  struct Frame { Contact contacts[MaxContacts]; uint8_t count=0; };
  using MapPoint = jc4880::Point(*)(int,int);
  explicit Jc4880TouchFrames(nice_gfx::TouchI2cBus &bus, uint8_t address=preset().touch.address,
                             uint16_t nativeWidth=preset().width, uint16_t nativeHeight=preset().height,
                             MapPoint mapPoint=jc4880::toGame)
      : nice_gfx::Gt911(bus,nativeWidth,nativeHeight,address), mapPoint_(mapPoint) {}
  bool getTouchFrame(Frame &out,uint16_t width,uint16_t height) {
    if (width != jc4880::Width || height != jc4880::Height || !mapPoint_) {
      status_ = nice_gfx::Status::InvalidArgument;
      return false;
    }
    nice_gfx::Gt911::Frame raw;
    if (!readFrame(raw)) return false;
    Frame mapped;
    mapped.count = raw.count;
    for (uint8_t i = 0; i < raw.count; ++i) {
      const auto &contact = raw.contacts[i];
      const auto point = mapPoint_(contact.x, contact.y);
      mapped.contacts[i] = {uint16_t(point.x), uint16_t(point.y), contact.pressure, contact.id};
    }
    out = mapped;
    return true;
  }
 private:
  static const nice_gfx::BoardPresetInfo &preset() {
    return nice_gfx::BoardPresetTraits<nice_gfx::BoardPresetId::Jc4880P443CIW>::info();
  }
  MapPoint mapPoint_;
};

// Single-producer/single-consumer transport. Caller supplies its platform lock.
// Preserve down/up, tracking IDs and every coordinate change in order.
// Out-and-back motion must remain visible to drag/cancel logic.
class Jc4880TouchQueue {
 public:
  using Frame=Jc4880TouchFrames::Frame;using Status=nice_gfx::Status;
  struct Sample{Frame frame;Status status=Status::Ok;uint32_t sampledAt=0;bool motion=false;};
  static constexpr size_t Capacity=64;
  bool publish(Frame f,Status status,uint32_t at){
    uint16_t ids=0;bool valid=f.count<=5;for(size_t k=0;valid&&k<f.count;k++){const auto&p=f.contacts[k];valid=p.id<16&&p.x<800&&p.y<480&&!(ids&uint16_t(1u<<p.id));if(valid)ids|=uint16_t(1u<<p.id);}if(!valid){f={};status=Status::IoError;}
    if(lost_){if(status!=Status::Ok||f.count)return false;lost_=false;previous_={};previousStatus_=Status::IoError;}
    const bool edge=status!=previousStatus_||mask(f)!=mask(previous_);
    if(!edge&&same(f,previous_))return false;
    previous_=f;previousStatus_=status;Sample next{f,status,at,!edge};
    if(count_==Capacity){++overflows_;head_=count_=0;lost_=true;rows_[0]={{},Status::IoError,at,false};count_=1;peak_=Capacity;return false;}
    rows_[(head_+count_)%Capacity]=next;++count_;if(count_>peak_)peak_=count_;return true;
  }
  bool pop(Sample&out){if(!count_)return false;out=rows_[head_];head_=(head_+1)%Capacity;--count_;return true;}
  bool popLatestMotion(Sample& out){
    if(!pop(out))return false;
    if(!out.motion)return true;
    while(count_ && rows_[head_].motion)pop(out);
    return true;
  }
  void discardPendingGesture(){
    head_=count_=0;
    lost_=true;
  }
  size_t depth()const{return count_;}size_t peak()const{return peak_;}uint32_t overflows()const{return overflows_;}
 private:
  static uint16_t mask(const Frame&f){uint16_t m=0;for(size_t i=0;i<f.count&&i<5;i++)m|=uint16_t(1u<<f.contacts[i].id);return m;}
  static bool same(const Frame&a,const Frame&b){if(a.count!=b.count)return false;for(size_t i=0;i<a.count;i++){bool found=false;for(size_t j=0;j<b.count;j++)if(a.contacts[i].id==b.contacts[j].id&&a.contacts[i].x==b.contacts[j].x&&a.contacts[i].y==b.contacts[j].y){found=true;break;}if(!found)return false;}return true;}
  Sample rows_[Capacity];Frame previous_;Status previousStatus_=Status::Ok;size_t head_=0,count_=0,peak_=0;uint32_t overflows_=0;bool lost_=false;
};
#if defined(ARDUINO_ARCH_ESP32)
// Only this worker owns GT911/Wire reads after beginPolling(). UI/Core routing
// stays on the game thread. A slow frame cannot overwrite a short down/up pair.
class Jc4880BufferedTouchFrames:public Jc4880TouchFrames {
 public:
  using Jc4880TouchFrames::Jc4880TouchFrames;
  struct PollStats{uint32_t polls=0,maxGapMs=0;size_t queued=0,peakQueued=0;uint32_t overflows=0;};
  bool beginPolling(){if(task_)return true;lastPoll_=::millis();return xTaskCreatePinnedToCore(run,"ng-touch",4096,this,3,&task_,0)==pdPASS;}
  bool getTouchFrame(Frame&out,uint16_t width,uint16_t height){
    return getTouchFrame(out,width,height,false);
  }
  bool getTouchFrame(Frame&out,uint16_t width,uint16_t height,bool latestMotion){
    if(!task_)return Jc4880TouchFrames::getTouchFrame(out,width,height);
    if(width!=800||height!=480){deliveredStatus_=nice_gfx::Status::InvalidArgument;return false;}
    Jc4880TouchQueue::Sample sample;
    takeSample(sample,latestMotion);
    if(deliveredStatus_!=nice_gfx::Status::Ok||!delivered_.count)return false;out=delivered_;return true;
  }
  // Event consumers distinguish an empty queue from an explicit release.
  bool takeSample(Jc4880TouchQueue::Sample& sample,bool latestMotion){
    portENTER_CRITICAL(&mux_);
    const bool changed=latestMotion?queue_.popLatestMotion(sample):queue_.pop(sample);
    portEXIT_CRITICAL(&mux_);
    if(changed){delivered_=sample.frame;deliveredStatus_=sample.status;}
    return changed;
  }
  nice_gfx::Status status()const{return task_?deliveredStatus_:Jc4880TouchFrames::status();}
  // Loading consumes no input. Drop old samples and wait for actual release
  // before treating a held finger as a new gesture on the new battlefield.
  void discardPendingGesture(){
    if(!task_)return;
    portENTER_CRITICAL(&mux_);
    queue_.discardPendingGesture();
    portEXIT_CRITICAL(&mux_);
    delivered_={};
    deliveredStatus_=nice_gfx::Status::Ok;
  }
  PollStats pollStats(){portENTER_CRITICAL(&mux_);auto out=stats_;out.queued=queue_.depth();out.peakQueued=queue_.peak();out.overflows=queue_.overflows();portEXIT_CRITICAL(&mux_);return out;}
 private:
  TaskHandle_t task_=nullptr;portMUX_TYPE mux_=portMUX_INITIALIZER_UNLOCKED;Jc4880TouchQueue queue_;Frame delivered_;nice_gfx::Status deliveredStatus_=nice_gfx::Status::Ok;PollStats stats_;uint32_t lastPoll_=0,faultAt_=0;bool faulting_=false;
  static void run(void*p){auto&self=*static_cast<Jc4880BufferedTouchFrames*>(p);for(;;){self.poll();const TickType_t wait=pdMS_TO_TICKS(5);vTaskDelay(wait?wait:1);}}
  void poll(){
    const uint32_t now=::millis();Frame f;const bool down=Jc4880TouchFrames::getTouchFrame(f,800,480);auto state=Jc4880TouchFrames::status();
    bool publish=true;if(state!=nice_gfx::Status::Ok){if(!faulting_){faulting_=true;faultAt_=now;}publish=uint32_t(now-faultAt_)>=30;f={};}else{faulting_=false;if(!down)f={};}
    portENTER_CRITICAL(&mux_);++stats_.polls;const uint32_t gap=uint32_t(now-lastPoll_);if(gap>stats_.maxGapMs)stats_.maxGapMs=gap;lastPoll_=now;if(publish)queue_.publish(f,state,now);portEXIT_CRITICAL(&mux_);
  }
};
#endif

} // namespace nice_gfx
