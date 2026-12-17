#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#include "Esp32Video.h"
#if SOC_LCD_RGB_SUPPORTED
#include "../../../Drivers/Display/Video/VideoControllers.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include <string.h>

namespace nice_gfx {
bool IRAM_ATTR VideoTransport::rgbDone(esp_lcd_panel_handle_t,
                                      const esp_lcd_rgb_panel_event_data_t *, void *context) {
  return complete(static_cast<VideoTransport*>(context)->completed_);
}
bool IRAM_ATTR VideoTransport::rgbVsync(esp_lcd_panel_handle_t,
                                      const esp_lcd_rgb_panel_event_data_t *,void *context){
  auto &s=*static_cast<VideoTransport*>(context);
  const uint32_t now=uint32_t(esp_timer_get_time());
  if(s.scanStats_)s.scanStats_->record(s.lastVsync_?uint32_t(now-s.lastVsync_):0,now);
  s.lastVsync_=now;return false;
}
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
bool IRAM_ATTR VideoTransport::rgbFrameDone(esp_lcd_panel_handle_t,
                                      const esp_lcd_rgb_panel_event_data_t *,void *context){
  auto &s=*static_cast<VideoTransport*>(context);
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  if(s.framePipelined_){
    const uint32_t sequence=s.pipelineArmed_.load(std::memory_order_acquire);
    uint32_t previous=s.pipelineAcknowledged_.load(std::memory_order_relaxed);
    if(!sequence||!s.flipPending_.load(std::memory_order_acquire)||previous==sequence||
       !s.pipelineAcknowledged_.compare_exchange_strong(previous,sequence,std::memory_order_acq_rel))return false;
    auto &stamp=s.presentationHistory_[sequence%PresentationHistory];
    stamp.sequence.store(0,std::memory_order_release);
    stamp.micros.store(uint32_t(esp_timer_get_time()),std::memory_order_relaxed);
    stamp.sequence.store(sequence,std::memory_order_release);
    s.pipelinePublished_.store(sequence,std::memory_order_release);
    if(s.copyStats_)__atomic_add_fetch(&s.copyStats_->frameSwitches,1u,__ATOMIC_RELAXED);
    // Publish all ownership/timestamp evidence before waking the producer.
    return s.frameCompleted_?complete(s.frameCompleted_):false;
  }
#endif
  // S31 reports the AXI GDMA link switch; S3 reports the bounce engine's
  // end-of-frame source latch. Both have stopped reading the old framebuffer.
  // S3 submission is serialized against this callback on the interrupt core.
  // VSYNC and color-copy callbacks cannot release either ownership fence.
  return s.frameCompleted_&&s.flipPending_.load(std::memory_order_acquire)?complete(s.frameCompleted_):false;
}
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S3)
void VideoTransport::publishS3Atomic(void *context){
  auto &s=*static_cast<VideoTransport *>(context);
  portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
  portENTER_CRITICAL(&guard);
  s.flipPending_.store(true,std::memory_order_release);
  s.atomicSubmitError_=esp_lcd_panel_draw_bitmap(s.panel_,0,0,int(s.rasterWidth()),int(s.rasterHeight()),s.rgbFramebuffer_);
  portEXIT_CRITICAL(&guard);
}
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
Status VideoTransport::waitAtomicFlip(){
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  if(framePipelined_)return waitPipelineFlip(true);
#endif
  if(!flipPending_.load(std::memory_order_acquire))return Status::Ok;
  const int64_t started=esp_timer_get_time();
  const bool done=frameCompleted_&&xSemaphoreTake(frameCompleted_,pdMS_TO_TICKS(250))==pdTRUE;
  if(copyStats_)copyStats_->linkWaitMicros+=uint64_t(esp_timer_get_time()-started);
  if(!done){if(copyStats_)++copyStats_->linkTimeouts;return result_=Status::IoError;}
  // One outstanding flip, one completion, and only this producer changes
  // indices. The ISR only signals; it never mutates a still-borrowed pointer.
  frontIndex_^=1;rgbFramebuffer_=rgbFrames_[frontIndex_^1];
  flipPending_.store(false,std::memory_order_release);if(copyStats_)++copyStats_->frameSwitches;return result_=Status::Ok;
}
Status VideoTransport::inheritAtomicRect(const DirtyRect &r){
  const int64_t started=esp_timer_get_time();
  const uint16_t *base=rgbFrames_[frontIndex_];
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  if(framePipelined_)base=pipelineBuffer(pipeline_.latest());
#endif
  const auto *front=base+size_t(r.y)*rasterWidth()+size_t(r.x);
  const PixelView view(front,size_t(r.width),size_t(r.height),rasterWidth(),PixelOrder::Native);
#if SOC_PPA_SUPPORTED
  // Front already contains the panel's channel order. The ordinary PPA copy
  // applies BGR conversion to application colors, so keep physical BGR
  // inheritance on the raw CPU copy rather than converting it a second time.
  if(!swapRedBlue_&&copyWithPpa(r.x,r.y,view)){if(copyStats_){copyStats_->inheritedPixels+=uint64_t(r.width)*r.height;copyStats_->inheritMicros+=uint64_t(esp_timer_get_time()-started);}return Status::Ok;}
#endif
  for(int32_t row=0;row<r.height;++row)memcpy(rgbFramebuffer_+size_t(r.y+row)*rasterWidth()+size_t(r.x),front+size_t(row)*rasterWidth(),size_t(r.width)*2);
  const Status result=synchronizeFramebuffer(r.x,r.y,size_t(r.width),size_t(r.height),true);
  if(copyStats_){copyStats_->inheritedPixels+=uint64_t(r.width)*r.height;copyStats_->inheritMicros+=uint64_t(esp_timer_get_time()-started);copyStats_->cpuPixels+=uint64_t(r.width)*r.height;}
  return result;
}
Status VideoTransport::beginAtomicFrame(const DirtyRect *regions,size_t count,bool explicitFrame){
  if(!panel_||!rasterReady()||!rgbFrames_[0]||!rgbFrames_[1])return Status::NotInitialized;
  if(count&&!regions)return Status::InvalidArgument;
  const bool bounded=count&&count<=AtomicMaxDamage;
  if(bounded)for(size_t i=0;i<count;++i){const auto &r=regions[i];
    if(r.x<0||r.y<0||r.width<=0||r.height<=0||int64_t(r.x)+r.width>rasterWidth()||int64_t(r.y)+r.height>rasterHeight())return Status::InvalidArgument;
  }
  if (frameOpen_) {
    if (explicitFrame) {
      recordAtomicDamage(regions, bounded ? count : 0);
      frameExplicit_ = true;
    }
    return Status::Ok;
  }
  frameDamageFull_ = false;
  frameDamage_.clear();
  recordAtomicDamage(regions, bounded ? count : 0);
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  DirtyRect needed[AtomicMaxInherit],next[AtomicMaxInherit];
  if(framePipelined_)return beginPipelineFrame(regions,bounded?count:0,explicitFrame,needed,next);
#else
  DirtyRect needed[AtomicMaxInherit],next[AtomicMaxInherit];
#endif
  Status s=wait();if(s==Status::Ok)s=waitAtomicFlip();if(s!=Status::Ok)return s;
  size_t neededCount=0;
  const DirtyRect full(0,0,int32_t(rasterWidth()),int32_t(rasterHeight()));
  if(staleFull_)needed[neededCount++]=full;
  else for(size_t i=0;i<staleCount_;++i)needed[neededCount++]=staleDamage_[i];
  bool overflow=false;
  // The back buffer differs from front only inside the previous frame's
  // damage. New declared damage is guaranteed to be replaced by the caller,
  // so inherit just stale-minus-new. In particular, steady map ROI needs no
  // frame clone. Bounded fragmentation falls back to one complete safe copy.
  for(size_t cut=0;bounded&&cut<count&&!overflow;++cut){size_t n=0;const auto &b=regions[cut];
    for(size_t i=0;i<neededCount&&!overflow;++i){const auto &a=needed[i];
      const int32_t left=a.x>b.x?a.x:b.x,top=a.y>b.y?a.y:b.y;
      const int32_t right=a.x+a.width<b.x+b.width?a.x+a.width:b.x+b.width;
      const int32_t bottom=a.y+a.height<b.y+b.height?a.y+a.height:b.y+b.height;
      const auto add=[&](int32_t x,int32_t y,int32_t w,int32_t h){if(w<=0||h<=0)return;if(n==AtomicMaxInherit){overflow=true;return;}next[n++]=DirtyRect(x,y,w,h);};
      if(right<=left||bottom<=top)add(a.x,a.y,a.width,a.height);
      else {add(a.x,a.y,a.width,top-a.y);add(a.x,bottom,a.width,a.y+a.height-bottom);add(a.x,top,left-a.x,bottom-top);add(right,top,a.x+a.width-right,bottom-top);}
    }
    if(!overflow){neededCount=n;for(size_t i=0;i<n;++i)needed[i]=next[i];}
  }
  if(overflow){needed[0]=full;neededCount=1;}
  // Inheritance never publishes and consumes every source synchronously.
  // An aborted/incomplete frame must re-inherit its whole back buffer.
  staleFull_=true;staleCount_=0;
  for(size_t i=0;i<neededCount;++i)if((s=inheritAtomicRect(needed[i]))!=Status::Ok)return s;
  frameOpen_=true;frameExplicit_=explicitFrame;return result_=Status::Ok;
}
// This history is used only to rebase other buffers after submission. A
// coalesced rectangle can include unchanged pixels; it must never be used
// as an overwrite promise when acquiring the current buffer.
void VideoTransport::recordAtomicDamage(const DirtyRect *regions, size_t count) {
  if (frameDamageFull_) return;
  frameDamageFull_ = count == 0;
  for (size_t i = 0; i < count; ++i) {
    const auto &r = regions[i];
    if (r.width == int32_t(rasterWidth()) && r.height == int32_t(rasterHeight())) {
      frameDamageFull_ = true;
      break;
    }
    frameDamage_.add(r, rasterWidth(), rasterHeight());
  }
  if (frameDamageFull_) frameDamage_.clear();
}

Status VideoTransport::ensureAtomicFrame(const DirtyRect *overwrite) {
  if (!frameAtomic_) return Status::Ok;
  // The first opaque draw replaces this exact rectangle before publication.
  // An unrestricted map instead needs the previous contents of the surface.
  if (!frameOpen_) return beginAtomicFrame(overwrite, overwrite ? 1 : 0, false);
  if (!frameExplicit_) recordAtomicDamage(overwrite, overwrite ? 1 : 0);
  return Status::Ok;
}
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S31)
PixelView VideoTransport::previousAtomicRgbPixels() const {
  if (interface_ != VideoInterface::RGB || !frameAtomic_ || !frameOpen_ ||
      swapRedBlue_ || result_ != Status::Ok) return {nullptr, 0};
  const uint16_t *pixels = rgbFrames_[frontIndex_];
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  if (framePipelined_) {
    if (pipeline_.faulted()) return {nullptr, 0};
    pixels = pipelineBuffer(pipeline_.latest());
  }
#endif
  if (pixels && pixels != rgbFramebuffer_) return {pixels, rasterWidth(), rasterHeight()};
  return {nullptr, 0};
}
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S31)
PixelView VideoTransport::presentedPixels() const {
  if (interface_ != VideoInterface::RGB || swapRedBlue_ || result_ != Status::Ok)
    return {nullptr, 0};
  const bool awaitingFlip = flipPending_.load(std::memory_order_acquire);
  const uint16_t *pixels = rgbFramebuffer_;
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  if (framePipelined_) {
    // Both the acknowledged front and the pending buffer are protected from
    // writes until the owner consumes the flip. Reading either remains safe
    // while another buffer is under construction on the same owner task.
    if (pipeline_.faulted()) return {nullptr, 0};
    const bool published = awaitingFlip &&
      pipelinePublished_.load(std::memory_order_acquire) == pipeline_.generation();
    pixels = pipelineBuffer(published ? pipeline_.pending() : pipeline_.front());
    return {pixels, rasterWidth(), rasterHeight()};
  }
#endif
  if (frameOpen_ || pending_) return {nullptr, 0};
  if (awaitingFlip && (!frameCompleted_ || uxSemaphoreGetCount(frameCompleted_) == 0)) return {nullptr, 0};
  if (frameAtomic_) pixels = rgbFrames_[frontIndex_ ^ (awaitingFlip ? 1 : 0)];
  return {pixels, rasterWidth(), rasterHeight()};
}
#endif

#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
Status VideoTransport::waitPipelineFlip(bool block){
  if(pipeline_.faulted())return result_=Status::IoError;
  if(!flipPending_.load(std::memory_order_acquire))return Status::Ok;
  const int64_t started=esp_timer_get_time();
  const bool done=frameCompleted_&&xSemaphoreTake(frameCompleted_,block?pdMS_TO_TICKS(250):0)==pdTRUE;
  if(block&&copyStats_)copyStats_->linkWaitMicros+=uint64_t(esp_timer_get_time()-started);
  if(!done){if(!block)return Status::Ok;if(copyStats_)++copyStats_->linkTimeouts;pipeline_.poison();return result_=Status::IoError;}
  if(pipelineAcknowledged_.load(std::memory_order_acquire)!=pipeline_.generation()||!pipeline_.acknowledge()){
    pipeline_.poison();return result_=Status::IoError;
  }
  frontIndex_=pipeline_.front();flipPending_.store(false,std::memory_order_release);
  // A third buffer may already be under CPU paint. Its mapped pointer must
  // not change when the older pending frame becomes the new displayed front.
  return result_=Status::Ok;
}
Status VideoTransport::beginPipelineFrame(const DirtyRect *regions,size_t count,bool explicitFrame,
    DirtyRect (&needed)[AtomicMaxInherit],DirtyRect (&next)[AtomicMaxInherit]){
  Status status=wait();if(status==Status::Ok)status=waitPipelineFlip(false);if(status!=Status::Ok)return status;
  if(!pipelineThird_||!pipeline_.acquire())return result_=Status::IoError;
  rgbFramebuffer_=pipelineBuffer(pipeline_.drawing());
  const DirtyRect full(0,0,int32_t(rasterWidth()),int32_t(rasterHeight()));
  const size_t inherit=pipeline_.inheritanceForDrawing(full,regions,count,needed,next);
  for(size_t i=0;i<inherit;++i)if((status=inheritAtomicRect(needed[i]))!=Status::Ok){pipeline_.abort();return status;}
  frameOpen_=true;frameExplicit_=explicitFrame;return result_=Status::Ok;
}
Status VideoTransport::commitPipelineFrame(){
  Status status=wait();if(status!=Status::Ok)return status;if(!frameOpen_)return result_;
  // The SDK exposes one pending DMA-link request, not a multi-frame queue.
  // Only this final submission fence waits; painting used the free third FB.
  status=waitPipelineFlip(true);if(status!=Status::Ok)return status;
  if(!panel_||!frameCompleted_||!pipeline_.canSubmit())return result_=Status::Busy;
  while(xSemaphoreTake(frameCompleted_,0)==pdTRUE){}
  const DirtyRect full(0,0,int32_t(rasterWidth()),int32_t(rasterHeight()));
  if(!pipeline_.submit(full,frameDamage_.data(),frameDamage_.size()))return result_=Status::Busy;
  pipelineArmed_.store(pipeline_.generation(),std::memory_order_release);
  flipPending_.store(true,std::memory_order_release);
  const esp_err_t error=esp_lcd_panel_draw_bitmap(panel_,0,0,int(rasterWidth()),int(rasterHeight()),rgbFramebuffer_);
  frameOpen_=frameExplicit_=false;
  if(error!=ESP_OK){pipeline_.poison();return result_=convert(error);} // Uncertain DMA ownership: never recycle.
  if(copyStats_)++copyStats_->frameCommits;
  return result_=Status::Ok;
}
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S31)
Status VideoTransport::mapFullOverwrite(NativeFramebuffer &frame) {
  frame = {};
  if (!frameAtomic_ || frameExplicit_ || swapRedBlue_ || !rgbFramebuffer_) return Status::Unsupported;
  const DirtyRect full(0, 0, int32_t(rasterWidth()), int32_t(rasterHeight()));
  const Status acquired = ensureAtomicFrame(&full);
  return acquired == Status::Ok ? mapNativeFramebuffer(frame) : acquired;
}
#endif

RgbConfig::RgbConfig() {
  rgb.data_width = 16;
  rgb.in_color_format = rgb.out_color_format = LCD_COLOR_FMT_RGB565;
  rgb.clk_src = LCD_CLK_SRC_DEFAULT;
  rgb.hsync_gpio_num = rgb.vsync_gpio_num = rgb.de_gpio_num = rgb.pclk_gpio_num = rgb.disp_gpio_num = decltype(rgb.disp_gpio_num)(-1);
  for (size_t i = 0; i < sizeof(rgb.data_gpio_nums) / sizeof(rgb.data_gpio_nums[0]); ++i)
    rgb.data_gpio_nums[i] = decltype(rgb.disp_gpio_num)(-1);
}
Status Esp32Rgb::begin() {
  if (config_.interruptCore < -1 || config_.interruptCore > 1) return Status::InvalidArgument;
  if (rasterReady()) return wait();
#if !CONFIG_FREERTOS_UNICORE
  if (config_.interruptCore >= 0 && config_.interruptCore != xPortGetCoreID()) {
    struct Request { Esp32Rgb *self; SemaphoreHandle_t done; Status result; } request{this,xSemaphoreCreateBinary(),Status::IoError};
    if (!request.done) return Status::NoMemory;
    const auto worker=[](void *context) {
      auto *r=static_cast<Request *>(context);
      r->result=r->self->beginConfigured();
      xSemaphoreGive(r->done);
      vTaskDelete(nullptr);
    };
    const BaseType_t created=xTaskCreatePinnedToCore(worker,"gfx-rgb-init",6144,&request,2,nullptr,config_.interruptCore);
    if (created!=pdPASS) {vSemaphoreDelete(request.done);return Status::NoMemory;}
    xSemaphoreTake(request.done,portMAX_DELAY);
    vSemaphoreDelete(request.done);return request.result;
  }
#else
  if (config_.interruptCore > 0) return Status::Unsupported;
#endif
  return beginConfigured();
}
Status Esp32Rgb::beginConfigured() {
  if (rasterReady()) return wait();
  const Status cleaned = shutdown();
  if (cleaned != Status::Ok) return cleaned;
  const auto *profile = videoControllerProfile(config_.controller, VideoInterface::RGB);
  if (!profile || !profile->supportsRgb) return fail(Status::Unsupported);
  // IDF 6 replaces bits_per_pixel with input/output color formats. Zero output
  // means the SDK uses the input format; other outputs require conversion.
  if (config_.rgb.in_color_format != LCD_COLOR_FMT_RGB565 ||
      (config_.rgb.out_color_format && config_.rgb.out_color_format != LCD_COLOR_FMT_RGB565))
    return fail(Status::Unsupported);
  if (config_.panel.bits_per_pixel != 16 || config_.rgb.flags.no_fb ||
      !(profile->rgbBitsMask & (1UL << 16))) return fail(Status::Unsupported);
  if (config_.rgb.data_width != 8 && config_.rgb.data_width != 16) return fail(Status::Unsupported);
  if (config_.reset < -1 || (config_.reset >= 0 && !validOutputPin(config_.reset)) ||
      !config_.rgb.timings.h_res || !config_.rgb.timings.v_res ||
      config_.rgb.timings.h_res > INT16_MAX || config_.rgb.timings.v_res > INT16_MAX || !config_.rgb.timings.pclk_hz ||
      (config_.panel.rgb_ele_order != LCD_RGB_ELEMENT_ORDER_RGB && config_.panel.rgb_ele_order != LCD_RGB_ELEMENT_ORDER_BGR) ||
      (!config_.init.commands && config_.init.count)) return fail(Status::InvalidArgument);
  const int controlPins[] = {config_.rgb.hsync_gpio_num, config_.rgb.vsync_gpio_num,
    config_.rgb.de_gpio_num, config_.rgb.pclk_gpio_num, config_.rgb.disp_gpio_num};
  for (size_t i = 0; i < sizeof(controlPins) / sizeof(controlPins[0]); ++i)
    if (config_.reset >= 0 && config_.reset == controlPins[i]) return fail(Status::InvalidArgument);
  for (size_t i = 0; i < config_.rgb.data_width; ++i)
    if (config_.reset >= 0 && config_.reset == config_.rgb.data_gpio_nums[i]) return fail(Status::InvalidArgument);
  if (config_.commandWrite && config_.createIo) return fail(Status::InvalidArgument);
  commandWrite_ = config_.commandWrite; commandContext_ = config_.commandContext;
  if (!profile->noCommand && !commandWrite_) {
    if (!config_.createIo) return fail(Status::InvalidArgument);
    const int commandPins[] = {config_.io3wire.line_config.cs_gpio_num,
      config_.io3wire.line_config.scl_gpio_num, config_.io3wire.line_config.sda_gpio_num};
    for (size_t i = 0; i < 3; ++i) {
      if (commandPins[i] < 0 && i == 0) continue;
      if (commandPins[i] == config_.reset) return fail(Status::InvalidArgument);
      for (size_t j = 0; j < sizeof(controlPins) / sizeof(controlPins[0]); ++j)
        if (commandPins[i] >= 0 && commandPins[i] == controlPins[j]) return fail(Status::InvalidArgument);
      for (size_t j = 0; j < config_.rgb.data_width; ++j)
        if (commandPins[i] >= 0 && commandPins[i] == config_.rgb.data_gpio_nums[j]) return fail(Status::InvalidArgument);
    }
    const Status prepared = prepareCommandSpi(config_.io3wire);
    if (prepared != Status::Ok) return fail(prepared);
  }
  esp_lcd_rgb_panel_config_t rgb=config_.rgb;
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  if(config_.frameAtomic){
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    if(rgb.flags.refresh_on_demand||!rgb.bounce_buffer_size_px)return fail(Status::Unsupported);
#else
    if(rgb.flags.refresh_on_demand||rgb.bounce_buffer_size_px)return fail(Status::Unsupported);
#endif
    rgb.num_fbs=2;rgb.flags.double_fb=false;
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
    if(ESP_RGB_LCD_PANEL_MAX_FB_NUM>=3)rgb.num_fbs=3;
#endif
  }
#else
  if(config_.frameAtomic)return fail(Status::Unsupported);
#endif
  esp_lcd_panel_handle_t created = nullptr;
  esp_err_t error = esp_lcd_new_rgb_panel(&rgb, &created);
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  // Allocation failure is the only safe automatic downgrade. Other driver
  // failures retain their original error and must not hide ownership faults.
  if(error==ESP_ERR_NO_MEM&&rgb.num_fbs==3){rgb.num_fbs=2;created=nullptr;error=esp_lcd_new_rgb_panel(&rgb,&created);}
#endif
  if (error != ESP_OK) return fail(error);
  if (!created) return fail(Status::Busy);
  panel_ = created; refreshOnDemand_ = config_.rgb.flags.refresh_on_demand;
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  if(config_.frameAtomic){
    frameCompleted_=xSemaphoreCreateBinary();if(!frameCompleted_)return fail(ESP_ERR_NO_MEM);
    void *first=nullptr,*second=nullptr,*third=nullptr;
    const auto acquired=rgb.num_fbs==3?esp_lcd_rgb_panel_get_frame_buffer(panel_,3,&first,&second,&third):
      esp_lcd_rgb_panel_get_frame_buffer(panel_,2,&first,&second);
    if(acquired!=ESP_OK)return fail(acquired);
    if(!first||!second||first==second)return fail(Status::InvalidArgument);
    rgbFrames_[0]=static_cast<uint16_t*>(first);rgbFrames_[1]=static_cast<uint16_t*>(second);
    frontIndex_=0;rgbFramebuffer_=rgbFrames_[1];frameAtomic_=true;staleFull_=true;staleCount_=0;
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
    if(rgb.num_fbs==3){
      if(!third||third==first||third==second)return fail(Status::InvalidArgument);
      pipelineThird_=static_cast<uint16_t*>(third);framePipelined_=true;
    }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    atomicCore_=xPortGetCoreID();
#endif
  }
#endif
  const Status initialized = initializeHardware(config_.controller, config_.panel, config_.init, config_.reset,
    config_.rgb.timings.h_res, config_.rgb.timings.v_res, 0, config_.displayOnInit,
    config_.rgb.disp_gpio_num >= 0);
  // Keep multi-buffer configurations on the established IDF copy path.
  if (initialized == Status::Ok && !config_.frameAtomic && config_.rgb.num_fbs <= 1 && !config_.rgb.flags.double_fb) {
    void *frame = nullptr;
    if (esp_lcd_rgb_panel_get_frame_buffer(panel_, 1, &frame) == ESP_OK)
      rgbFramebuffer_ = static_cast<uint16_t *>(frame);
  }
  copyStats_=config_.copyStats;
  if(copyStats_){
    *copyStats_=VideoCopyStats{};copyStats_->framebufferCount=uint8_t(rgb.num_fbs?rgb.num_fbs:1);
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
    copyStats_->pipelinedFramebuffers=framePipelined_;
#endif
    copyStats_->presentationContext=this;
    copyStats_->presentationSequenceReader=+[](const void *context){return static_cast<const VideoTransport*>(context)->presentationSequence();};
    copyStats_->presentationTimestampReader=+[](const void *context,uint32_t sequence,uint32_t &micros){return static_cast<const VideoTransport*>(context)->presentationTimestamp(sequence,micros);};
  }
  scanStats_=config_.scanStats;if(scanStats_)scanStats_->reset();
#if SOC_PPA_SUPPORTED && defined(CONFIG_IDF_TARGET_ESP32S31)
  if(initialized==Status::Ok&&rgbFramebuffer_&&config_.usePpa){
    ppa_client_config_t client={};client.oper_type=PPA_OPERATION_SRM;client.max_pending_trans_num=1;
    if(ppa_register_client(&client,&ppaCopy_)!=ESP_OK)ppaCopy_=nullptr;
    if(copyStats_)copyStats_->ppaReady=ppaCopy_!=nullptr;
    client.oper_type=PPA_OPERATION_FILL;
    if(ppa_register_client(&client,&ppaFill_)!=ESP_OK)ppaFill_=nullptr;
    if(copyStats_)copyStats_->ppaFillReady=ppaFill_!=nullptr;
  }
#endif
  return initialized;
}
Status Esp32Rgb::setPixelClockHz(uint32_t hz){
  if(!panel_||!rasterReady())return Status::NotInitialized;
  if(hz<100000||hz>80000000)return Status::InvalidArgument;
  const Status s=convert(esp_lcd_rgb_panel_set_pclk(panel_,hz));
  if(s==Status::Ok)config_.rgb.timings.pclk_hz=hz;
  return s;
}
TransportInfo Esp32Rgb::info() const {
  TransportInfo result;
  result.frequency = config_.rgb.timings.pclk_hz; result.clock = config_.rgb.pclk_gpio_num;
  result.lanes = uint8_t(config_.rgb.data_width);
  for (size_t i = 0; i < 16 && i < config_.rgb.data_width; ++i) result.data[i] = config_.rgb.data_gpio_nums[i];
  return result;
}
} // namespace nice_gfx
#endif
#endif
