#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#include "Esp32Video.h"
#if SOC_LCD_RGB_SUPPORTED || SOC_MIPI_DSI_SUPPORTED
#include "../../../Drivers/Display/Video/VideoControllers.h"
#include "../Esp32Platform.h"
#include "driver/gpio.h"
#if !NICE_GFX_NATIVE_IDF && __has_include(<esp32-hal-periman.h>)
#include <esp32-hal-periman.h>
#endif
#include "esp_heap_caps.h"
#include "esp_timer.h"
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#include "esp_ipc.h"
#endif
#include "freertos/task.h"
#include <string.h>
#include <algorithm>
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "esp_cache.h"
#include "esp_memory_utils.h"
#include "hal/cache_hal.h"
#endif

#if NICE_GFX_P4_NATIVE_STAGE_PROVIDER && defined(CONFIG_IDF_TARGET_ESP32P4) && SOC_PPA_SUPPORTED && NICE_GFX_P4_RENDER_SDK_SUPPORTED
#define NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE 1
#include "../Presentation/NativeStageEngine.h"
#else
#define NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE 0
#endif

namespace nice_gfx {
#include "../Presentation/NativePresentationBridge.inc.h"
bool VideoTransport::supportsNativeStage()const{
#if NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE
  return interface_==VideoInterface::MIPI&&mipiAtomic_&&ppaCopy_&&ppaCacheLine_&&ppaCacheLine_<=64&&64%ppaCacheLine_==0&&!swapRedBlue_&&panel_&&mipiFrames_[0]&&mipiFrames_[1]&&mipiInitCore_==1;
#else
  return false;
#endif
}
NativeStageProviderStats VideoTransport::nativeStageProviderStats()const{
#if NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE
  if(nativeStageEngine_)return nativeStageEngine_->stats;
#endif
  return {};
}
NativeStageTransfer VideoTransport::copyNativeStage(const NativeFramebuffer&frame,const DirtyRect&r,const NativeStageSource&source)noexcept{
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return copyNativeDrawingStage(mipiDrawingLease_,frame,r,source);
#endif
#if NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE
  if(mipiAtomicFailure_!=Status::Ok)return {mipiAtomicFailure_,false,false};
  if(nativeStageEngine_&&(nativeStageEngine_->pending||nativeStageEngine_->ownerTask!=xTaskGetCurrentTaskHandle())){
    const auto poison=+[](void*context,Status status){static_cast<VideoTransport*>(context)->failMipiAtomic(status);};
    nativeStageEngine_->fail(poison,this);return {mipiAtomicFailure_,false,false};
  }
  // Failed ownership is not Unsupported: the caller must never CPU-fallback
  // into an unknown or currently scanned allocation.
  if(!supportsNativeStage()||!mipiAtomicOpen_||!mipiAtomicExplicit_||mipiAtomicPending_||pending_||mipiFullInheritPending_||mipiPartialInheritPending_||mipiPrefetchActive_||mipiPrefetchReady_||retainedTags_.open()||mipiFront_>1||
    mipiFrames_[0]==mipiFrames_[1]||rgbFramebuffer_!=mipiFrames_[mipiFront_^1]||!frame.fencedAtomicMipiRmw||frame.pixels!=rgbFramebuffer_||frame.width!=rasterWidth()||frame.height!=rasterHeight()||frame.stride!=rasterWidth()||frame.bytes!=rasterWidth()*rasterHeight()*2||
    !ppaCacheLine_||ppaCacheLine_>64||64%ppaCacheLine_||xPortInIsrContext()||!xPortCanYield()||xPortGetCoreID()!=1||xTaskGetCoreID(nullptr)!=1)return {failMipiAtomic(Status::IoError),false,false};
  bool declared=mipiDamageFull_;for(size_t i=0;i<mipiDamageCount_;++i){const auto&d=mipiDamage_[i];declared|=r.x>=d.x&&r.y>=d.y&&int64_t(r.x)+r.width<=int64_t(d.x)+d.width&&int64_t(r.y)+r.height<=int64_t(d.y)+d.height;}
  if(!declared||!detail::NativeStageEngine::validSource(source,r))return {failMipiAtomic(Status::IoError),false,false};
#if defined(CONFIG_SECURE_FLASH_ENC_ENABLED) && CONFIG_SECURE_FLASH_ENC_ENABLED
  return {};
#endif
  if(!detail::NativeStageEngine::geometry(frame,r,source))return {};
#if !NICE_GFX_NATIVE_STAGE_DIAGNOSTIC_VALIDATION
  if(r.pixels()<4096)return {};
#endif
  if(!nativeStageEngine_){const Status created=detail::NativeStageEngine::create(nativeStageEngine_,frame);if(created!=Status::Ok)return {created==Status::Unsupported?created:failMipiAtomic(created),false,false};}
  const auto poison=+[](void*context,Status status){static_cast<VideoTransport*>(context)->failMipiAtomic(status);};
  auto result=nativeStageEngine_->run(frame,r,source,poison,this);if(result.status!=Status::Ok&&result.status!=Status::Unsupported)failMipiAtomic(result.status);return result;
#else
  (void)frame;(void)r;(void)source;return {};
#endif
}


Status VideoTransport::convert(esp_err_t error) {
  switch (error) {
    case ESP_OK: return Status::Ok;
    case ESP_ERR_INVALID_ARG: return Status::InvalidArgument;
    case ESP_ERR_NO_MEM: return Status::NoMemory;
    case ESP_ERR_NOT_SUPPORTED: return Status::Unsupported;
    case ESP_ERR_INVALID_STATE: return Status::Busy;
    default: return Status::IoError;
  }
}

bool IRAM_ATTR VideoTransport::complete(void *context) {
  SemaphoreHandle_t semaphore = static_cast<SemaphoreHandle_t>(context);
  if (xPortInIsrContext()) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(semaphore, &woken);
    return woken == pdTRUE;
  }
  xSemaphoreGive(semaphore);
  return false;
}

#if defined(CONFIG_IDF_TARGET_ESP32P4)
#if NICE_GFX_P4_NATIVE_STAGE_PROVIDER
bool VideoTransport::nativeStagePending() const {
#if NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE
  return nativeStageEngine_ && nativeStageEngine_->pending;
#else
  return false;
#endif
}
#endif

Status VideoTransport::failMipiAtomic(Status status){
#if NICE_GFX_P4_NATIVE_PRESENTATION_OPAQUE_FILL && NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE
  if(nativeFillEngine_){nativeFillEngine_->disabled=true;nativeFillEngine_->stats.disabled=true;}
#endif
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)mipiPresentation_.fault();
#endif
  retainedTags_.reset();
  // Ownership after an SDK submission error or missing DMA fence is unknown.
  // Keep both SDK buffers unavailable to writers until shutdown stops the panel.
  if(status==Status::Ok)status=Status::IoError;
  if(mipiAtomicFailure_==Status::Ok)mipiAtomicFailure_=status;
  return result_=mipiAtomicFailure_;
}
#endif

Status VideoTransport::wait() {
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return copyOnlyMipiWait();
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  const Status inherited=drainMipiInheritancePrefetch();if(inherited!=Status::Ok)return inherited;
  if(mipiAtomic_&&mipiAtomicFailure_!=Status::Ok)return mipiAtomicFailure_;
#endif
  if (!pending_) return Status::Ok;
  // Accepted DMA copies must finish before their staging memory can be reused.
  if (!completed_ || xSemaphoreTake(completed_, portMAX_DELAY) != pdTRUE)
    return result_ = Status::IoError;
  pending_ = false;
  return result_;
}

Status VideoTransport::poll(uint32_t) {
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(mipiPresentationBound_&&mipiAtomicPending_&&!mipiTypedPending_&&
     mipiPresentationTask()&&mipiPresentationSelected()){
    bool retired=false;
    const Status observed=observeMipiPresentation(false,retired);
    return observed==Status::Ok?claimMipiPresentation(retired):observed;
  }
#endif
  return Status::Ok;
}

Status VideoTransport::present() {
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return presentMipiPresentation();
#endif
  if (!panel_ || !rasterReady()) return Status::NotInitialized;
  const Status s = wait();
  if (s != Status::Ok) return s;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(interface_==VideoInterface::MIPI){
    if(mipiAtomic_){
      if(mipiAtomicOpen_&&!mipiAtomicExplicit_)return commitMipiAtomicFrame();
      return waitMipiAtomicFlip();
    }
    if(mipiFrame_)return result_;
    mipiBatch_=false;
    return flushMipiDirty();
  }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  if(frameAtomic_)return frameOpen_&&!frameExplicit_?commitFrame():result_;
#endif
#if SOC_LCD_RGB_SUPPORTED
  if (interface_ == VideoInterface::RGB && refreshOnDemand_)
    return result_ = convert(esp_lcd_rgb_panel_refresh(panel_));
#endif
  return result_;
}

Status VideoTransport::beginWrite(){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_)return beginMipiAtomicFrame(false);
  if(interface_==VideoInterface::MIPI&&mipiDirty_)mipiBatch_=true;
#endif
  return Status::Ok;
}

Status VideoTransport::beginFrame(const DirtyRect *regions,size_t count){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_)return beginMipiAtomicFrame(true,regions,count);
  if(interface_==VideoInterface::MIPI&&mipiDirty_){
    if(!mipiFrame_){const Status s=flushMipiDirty();if(s!=Status::Ok)return s;}
    mipiFrame_=true;
  }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  if(frameAtomic_)return beginAtomicFrame(regions,count,true);
#endif
  (void)regions;(void)count;return Status::Ok;
}
Status VideoTransport::beginRepaintFrame(const DirtyRect *regions,size_t count){
#if NICE_GFX_FRAME_REPAINT_INHERIT && defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_&&!mipiAtomicOpen_&&count&&count<=MipiMaxDamage&&regions&&
     !xPortInIsrContext()&&xPortCanYield())return beginMipiAtomicFrame(true,regions,count,true);
#else
  (void)regions;(void)count;
#endif
  return Status::Unsupported;
}
Status VideoTransport::beginRetainedRepaintFrame(const DirtyRect *damage,size_t count,const RetainedRepaintRequest *requests,size_t requested,RetainedRepaintReceipt *receipts){
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return Status::Unsupported;
#endif
#if NICE_GFX_UI_RETAINED_CHART_INK && NICE_GFX_FRAME_REPAINT_INHERIT && defined(CONFIG_IDF_TARGET_ESP32P4) && !NICE_GFX_P4_MIPI_INHERIT_PREFETCH
  if(!mipiAtomic_||mipiAtomicOpen_||mipiAtomicFailure_!=Status::Ok||swapRedBlue_||!damage||!count||count>MipiMaxDamage||!requests||!receipts||!requested||requested>4||xPortInIsrContext()||!xPortCanYield()||xPortGetCoreID()!=1||xTaskGetCoreID(nullptr)!=1)return Status::Unsupported;
  retainedAcquiring_=true;const auto s=beginMipiAtomicFrame(true,damage,count,true);retainedAcquiring_=false;if(s!=Status::Ok)return s;
  const auto issued=retainedTags_.begin(mipiFront_^1,reinterpret_cast<uintptr_t>(rgbFramebuffer_),requests,requested,damage,count,receipts);
  if(issued!=Status::Ok)abortFrame();return issued;
#else
  (void)damage;(void)count;(void)requests;(void)requested;(void)receipts;return Status::Unsupported;
#endif
}
Status VideoTransport::validateRetainedRepaintFrame(const RetainedRepaintReceipt*r,size_t n){return retainedTags_.validate(r,n);}
Status VideoTransport::certifyRetainedRepaintFrame(const RetainedRepaintReceipt*r,size_t n){return retainedTags_.certify(r,n);}
Status VideoTransport::mapRetainedRepaintFramebuffer(const RetainedRepaintReceipt*r,size_t n,NativeFramebuffer&frame){
  const auto valid=retainedTags_.validate(r,n);if(valid!=Status::Ok){frame=NativeFramebuffer{};return valid;}
  retainedMapping_=true;const auto s=mapNativeFramebuffer(frame);retainedMapping_=false;return s;
}
Status VideoTransport::commitFrame(){
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return commitMipiPresentationLegacy();
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(interface_==VideoInterface::MIPI){
    if(mipiAtomic_){const bool retained=retainedTags_.open();if(retained&&!retainedTags_.commitReady()){abortFrame();return Status::Busy;}
      const auto s=commitMipiAtomicFrame();if(retained)retainedTags_.fencedCommit(s==Status::Ok);return s;}
    mipiFrame_=mipiBatch_=false;
    const Status s=flushMipiDirty();
    if(s==Status::Ok&&copyStats_)++copyStats_->frameCommits;
    return s;
  }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  if(frameAtomic_){
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
    if(framePipelined_)return commitPipelineFrame();
#endif
    const Status s=wait();if(s!=Status::Ok)return s;
    if(!frameOpen_)return result_;
    if(!panel_||!frameCompleted_||flipPending_.load(std::memory_order_acquire))return result_=Status::Busy;
    while(xSemaphoreTake(frameCompleted_,0)==pdTRUE){}
    // Arm before draw_bitmap: the link-switch interrupt may arrive before
    // that SDK call returns. Keep the just-submitted buffer immutable until
    // the next acquisition consumes the independent frame-complete fence.
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    // S3's bounce completion latches the next source BEFORE our callback.
    // Publish on that same core with its IRQ masked, so an old-source latch
    // cannot race the submission and falsely release the old front buffer.
    esp_err_t error=ESP_OK;
    if(xPortGetCoreID()==atomicCore_)publishS3Atomic(this);
    else error=esp_ipc_call_blocking(atomicCore_,publishS3Atomic,this);
    if(error==ESP_OK)error=atomicSubmitError_;
#else
    flipPending_.store(true,std::memory_order_release);
    const esp_err_t error=esp_lcd_panel_draw_bitmap(panel_,0,0,int(rasterWidth()),int(rasterHeight()),rgbFramebuffer_);
#endif
    if(error!=ESP_OK){
      // A failed submission has uncertain DMA ownership. Do not disarm or
      // recycle either buffer. A later wait may recover a completion; shutdown
      // can always stop/delete the panel before releasing its callback state.
      frameOpen_=frameExplicit_=false;staleFull_=true;staleCount_=0;
      return result_=convert(error);
    }
    staleFull_=frameDamageFull_;staleCount_=frameDamage_.size();
    for(size_t i=0;i<staleCount_;++i)staleDamage_[i]=frameDamage_[i];
    if(copyStats_)++copyStats_->frameCommits;
    frameOpen_=frameExplicit_=false;return result_=Status::Ok;
  }
#endif
  return present();
}
Status VideoTransport::abortFrame(){
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return abortMipiPresentationLegacy();
#endif
#if NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE
  if (nativeStagePending()) return failMipiAtomic(Status::IoError);
#endif
  retainedTags_.abort();
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(interface_==VideoInterface::MIPI){
    if(mipiAtomic_){
      const bool prefetched=mipiPrefetchActive_||mipiPrefetchReady_;
      const Status inherited=drainMipiInheritancePrefetch();if(inherited!=Status::Ok)return inherited;
      if(prefetched){mipiPrefetchReady_=false;mipiStaleFull_=true;mipiStaleCount_=0;}
      if(mipiAtomicFailure_!=Status::Ok)return mipiAtomicFailure_;
      const Status s=wait();if(s!=Status::Ok)return failMipiAtomic(s);
      if(mipiAtomicPending_)return waitMipiAtomicFlip();
      // Discard the inactive partial frame. The next acquisition re-inherits
      // the entire last published frame; no partial/aborted frame is submitted.
      if(mipiAtomicOpen_){mipiStaleFull_=true;mipiStaleCount_=0;}
      mipiAtomicOpen_=mipiAtomicExplicit_=mipiFrame_=mipiBatch_=false;
      if(copyStats_)++copyStats_->frameAborts;
      return result_=Status::Ok;
    }
    // Single-buffer batching cannot roll back pixels. Publish accepted CPU
    // writes even on abort, so later DMA does not observe stale memory.
    mipiFrame_=mipiBatch_=false;
    if(copyStats_)++copyStats_->frameAborts;
    return flushMipiDirty();
  }
#endif
  const Status s=wait();
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  if(frameAtomic_&&frameOpen_){
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
    if(framePipelined_)pipeline_.abort();
#endif
    frameOpen_=frameExplicit_=false;staleFull_=true;staleCount_=0;if(copyStats_)++copyStats_->frameAborts;}
#endif
  return s;
}

uint32_t VideoTransport::presentationSequence()const{
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(mipiPresentationBound_&&mipiAtomicFailure_==Status::Ok&&mipiPresentationSelected())return mipiSelectedSequence_+1;
#endif
  return mipiSelectedSequence_;
#elif NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  return framePipelined_?pipelinePublished_.load(std::memory_order_acquire):0;
#else
  return 0;
#endif
}
bool VideoTransport::presentationTimestamp(uint32_t sequence,uint32_t &micros)const{
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(mipiPresentationBound_&&sequence==mipiSelectedSequence_+1&&mipiPresentationSelected()){
    micros=mipiDmaTimestamp(mipiPresentationReceipt_.baseline+mipiPresentationReceipt_.required);
    return micros!=0;
  }
#endif
  if(!sequence||mipiSelectedSequence_-sequence>=MipiSelectionHistory)return false;
  const uint32_t timestamp=mipiSelectedMicros_[sequence%MipiSelectionHistory];
  if(!timestamp)return false;
  micros=timestamp;
  return true;
#elif NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  if(!framePipelined_||!sequence)return false;
  const auto &stamp=presentationHistory_[sequence%PresentationHistory];
  if(stamp.sequence.load(std::memory_order_acquire)!=sequence)return false;
  const uint32_t time=stamp.micros.load(std::memory_order_relaxed);
  if(stamp.sequence.load(std::memory_order_acquire)!=sequence)return false;
  micros=time;return true;
#else
  (void)sequence;(void)micros;return false;
#endif
}

Status VideoTransport::mapNativeFramebuffer(NativeFramebuffer &frame) {
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return mapMipiPresentationLegacy(frame);
#endif
  frame = NativeFramebuffer();
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32P4)
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(interface_ != VideoInterface::MIPI)return Status::Unsupported;
#endif
  // Atomic RGB maps its inactive buffer; single-buffer RGB565 MIPI maps the
  // SDK-owned scanout surface. BGR and multi-buffer DPI remain unmapped.
  if (!panel_ || !rasterReady()) return Status::NotInitialized;
  if (!rgbFramebuffer_ || swapRedBlue_) return Status::Unsupported;
  const Status s = wait();
  if (s != Status::Ok) return s;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if (mipiAtomic_) {
    const Status acquired = beginMipiAtomicFrame(false);
    if (acquired != Status::Ok) return acquired;
    // Explicit frames have caller-declared damage. An implicit map grants
    // unrestricted access to the inactive surface until it is presented.
    if (!mipiAtomicExplicit_) {
      mipiDamageFull_ = true;
      mipiDamageCount_ = 0;
    }
  }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  const Status acquired=ensureAtomicFrame();if(acquired!=Status::Ok)return acquired;
#endif
  if(!retainedMapping_)retainedTags_.ordinaryDamage(
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    mipiFront_^1,
#else
    0,
#endif
    nullptr,0);
  frame.pixels = rgbFramebuffer_;
  frame.width = frame.stride = rasterWidth(); frame.height = rasterHeight();
  frame.bytes = frame.stride * frame.height * sizeof(uint16_t);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  frame.fencedAtomicMipiRmw=mipiAtomic_&&mipiAtomicOpen_&&!mipiAtomicPending_&&!pending_&&
    !mipiFullInheritPending_&&!mipiPartialInheritPending_&&mipiAtomicFailure_==Status::Ok&&mipiFront_<2&&
    mipiFrames_[0]&&mipiFrames_[1]&&mipiFrames_[0]!=mipiFrames_[1]&&rgbFramebuffer_==mipiFrames_[mipiFront_^1];
#endif
  return Status::Ok;
#else
  return Status::Unsupported;
#endif
}

Status VideoTransport::shutdown() {
#if NICE_GFX_P4_NATIVE_PRESENTATION_OPAQUE_FILL && NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE && NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE
  if(mipiFillPreparing_)return result_=failMipiAtomic(Status::IoError);
  const Status filled=drainNativeDrawingFill();
  if(filled!=Status::Ok&&nativeFillEngine_&&(nativeFillEngine_->preparing||nativeFillEngine_->pending))return result_=filled;
#endif
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_){const Status quiet=quiesceMipiPresentation();if(quiet!=Status::Ok)return result_=quiet;}
#endif
#if NICE_GFX_NATIVE_STAGE_ENGINE_AVAILABLE
  const Status stageReleased=detail::NativeStageEngine::dispose(nativeStageEngine_);if(stageReleased!=Status::Ok)return result_=stageReleased;
#if NICE_GFX_P4_NATIVE_PRESENTATION_OPAQUE_FILL
  const Status fillReleased=detail::NativeStageEngine::dispose(nativeFillEngine_);if(fillReleased!=Status::Ok)return result_=fillReleased;
#endif
#endif
  retainedTags_.reset();
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  drainMipiInheritancePrefetch();
  // Never uninstall an engine/free SDK FBs while an accepted copy owns them.
  // Normal operation drains synchronously. This guard also covers cleanup.
  if(mipiFullInheritPending_)drainMipiFullInheritanceGdma();
  if(mipiPartialInheritPending_)drainMipiPartialInheritancePpa();
#endif
  const Status first = wait();
  if (first != Status::Ok && pending_) return result_ = first;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiGdma_){const Status s=convert(esp_async_memcpy_uninstall(mipiGdma_));if(s!=Status::Ok)return result_=s;mipiGdma_=nullptr;}
  if(mipiGdmaDone_){vSemaphoreDelete(mipiGdmaDone_);mipiGdmaDone_=nullptr;}
  mipiGdmaVerified_=false;
  mipiFullInheritPending_=mipiFullInheritVerified_=false;
#if NICE_GFX_P4_MIPI_NO_PPA_FULL_INHERIT
  mipiPpaConfigured_=false;
#endif
  if(mipiPartialInheritPpa_){const Status s=convert(ppa_unregister_client(mipiPartialInheritPpa_));if(s!=Status::Ok)return result_=s;mipiPartialInheritPpa_=nullptr;}
  if(mipiPartialInheritDone_){vSemaphoreDelete(mipiPartialInheritDone_);mipiPartialInheritDone_=nullptr;}
  mipiPartialInheritPending_=mipiPartialInheritVerified_=false;
  mipiPrefetchActive_=mipiPrefetchReady_=false;mipiOwnershipEpoch_=mipiPrefetchGeneration_=0;
  mipiPrefetchSource_=nullptr;mipiPrefetchTarget_=mipiPrefetchRows_=nullptr;mipiPrefetchIndex_=MipiMaxDamage;mipiPrefetchRowBytes_=0;
  if(copyStats_)copyStats_->inheritPrefetchPending=false;
  if(copyStats_)copyStats_->partialInheritPpaReady=false;
#endif
#if SOC_PPA_SUPPORTED && (defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4))
  if(ppaFill_){const Status s=convert(ppa_unregister_client(ppaFill_));if(s!=Status::Ok)return result_=s;ppaFill_=nullptr;}
  if(ppaCopy_){const Status s=convert(ppa_unregister_client(ppaCopy_));if(s!=Status::Ok)return result_=s;ppaCopy_=nullptr;}
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(mipiCopyDone_){vSemaphoreDelete(mipiCopyDone_);mipiCopyDone_=nullptr;}
#endif
  ppaVerified_=ppaPartialVerified_=false;
  ppaFillVerified_=ppaFillPartialVerified_=ppaFillRejected_=false;
#endif
#if SOC_LCD_RGB_SUPPORTED
  if(copyStats_){copyStats_->ppaReady=false;copyStats_->ppaFillReady=false;copyStats_->gdmaReady=false;copyStats_->fullInheritGdmaReady=false;}
#endif
  stopRaster();
  if (panel_) {
    const Status s = convert(esp_lcd_panel_del(panel_));
    // A failed delete may leave DMA running. Its resources and callback
    // semaphore must survive, and a later explicit shutdown can retry.
    if (s != Status::Ok) return result_ = first == Status::Ok ? s : first;
    panel_ = nullptr; rgbFramebuffer_ = nullptr;
  }
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiDirty_){heap_caps_free(mipiDirty_);mipiDirty_=nullptr;}
  mipiDirtyTop_=mipiDirtyBottom_=ppaCacheLine_=0;
  mipiBatch_=mipiFrame_=false;
  mipiCopyDma2d_=false;
  deferAtomicWriteback_=false;
  // panel_del above has stopped DMA and callbacks before releasing the fence.
  if(mipiFrameFence_){vSemaphoreDelete(mipiFrameFence_);mipiFrameFence_=nullptr;}
  mipiAtomic_=mipiAtomicOpen_=mipiAtomicExplicit_=mipiAtomicPending_=false;
  mipiFrames_[0]=mipiFrames_[1]=nullptr;mipiFront_=0;mipiDirectSdkDpi_=false;
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  mipiFrames_[2]=nullptr;mipiSdkFramebufferCount_=0;mipiPresentationBound_=false;
  mipiPresentation_=detail::NativePresentationState{};mipiPresentationOwner_=0;mipiPresentationTask_=nullptr;
  mipiDrawingLease_=mipiReadyLease_={};mipiPresentationReceipt_=mipiRetiredReceipt_={};
  mipiTypedDrawing_=mipiTypedReady_=mipiTypedPending_=mipiTypedRetired_=false;
#endif
  mipiAtomicFailure_=Status::Ok;mipiFrameSequence_.store(0);mipiFenceBaseline_=0;mipiSelectedSequence_=0;
  mipiInitCore_=-1;mipiInterruptCore_.store(-1);mipiFenceCompletions_=2;
  mipiStaleFull_=mipiDamageFull_=true;mipiStaleCount_=mipiDamageCount_=0;
#endif
#if SOC_LCD_RGB_SUPPORTED
  if(copyStats_){copyStats_->presentationContext=nullptr;copyStats_->presentationSequenceReader=nullptr;copyStats_->presentationTimestampReader=nullptr;}
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  frameAtomic_=frameOpen_=frameExplicit_=false;flipPending_.store(false,std::memory_order_release);
  rgbFrames_[0]=rgbFrames_[1]=nullptr;frontIndex_=0;staleFull_=true;staleCount_=0;frameDamage_.clear();
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
  framePipelined_=false;pipelineThird_=nullptr;pipeline_=detail::RgbAtomicPipeline{};
  pipelineArmed_.store(0);pipelineAcknowledged_.store(0);pipelinePublished_.store(0);
  for(auto &stamp:presentationHistory_){stamp.sequence.store(0);stamp.micros.store(0);}
#endif
  if(frameCompleted_){vSemaphoreDelete(frameCompleted_);frameCompleted_=nullptr;}
#endif
  if (io_) {
    const Status s = convert(esp_lcd_panel_io_del(io_));
    if (s != Status::Ok) return result_ = first == Status::Ok ? s : first;
    io_ = nullptr;
  }
#if SOC_MIPI_DSI_SUPPORTED
  if (dsiBus_) {
    const Status s = convert(esp_lcd_del_dsi_bus(static_cast<esp_lcd_dsi_bus_handle_t>(dsiBus_)));
    if (s != Status::Ok) return result_ = first == Status::Ok ? s : first;
    dsiBus_ = nullptr;
  }
  if (ldo_) {
    const Status s = convert(esp_ldo_release_channel(static_cast<esp_ldo_channel_handle_t>(ldo_)));
    if (s != Status::Ok) return result_ = first == Status::Ok ? s : first;
    ldo_ = nullptr;
  }
#endif
  if (completed_) { vSemaphoreDelete(completed_); completed_ = nullptr; }
  if (scratch_) { heap_caps_free(scratch_); scratch_ = nullptr; }
  hasSpi_ = hasDisplayPin_ = refreshOnDemand_ = swapRedBlue_ = false;
#if SOC_LCD_RGB_SUPPORTED
  copyStats_=nullptr;scanStats_=nullptr;lastVsync_=0;
#endif
  commandWrite_ = nullptr; commandContext_ = nullptr;
  return result_ = first;
}
void VideoTransport::end() {
  // RGB and DPI callbacks both borrow this object until panel deletion.
  // Only shutdown() can report a failed attempt and leave ownership to the
  // caller. end() also runs during destruction, so it must keep the owner alive.
  while (shutdown() != Status::Ok && panel_) vTaskDelay(1);
}
Status VideoTransport::fail(Status reason) { shutdown(); return result_ = reason; }
Status VideoTransport::fail(esp_err_t error) { return fail(convert(error)); }

Status VideoTransport::prepareCommandSpi(const VideoSpiConfig &config) {
  if (config.spi_mode > 3 || !config.expect_clk_speed ||
      config.lcd_cmd_bytes != 1 || config.lcd_param_bytes != 1 || !config.flags.use_dc_bit)
    return Status::InvalidArgument;
  const int pins[] = {config.line_config.cs_gpio_num, config.line_config.scl_gpio_num,
                      config.line_config.sda_gpio_num};
  for (size_t i = 0; i < 3; ++i) {
    if (i == 0 && pins[i] == -1) continue;
    if (!validOutputPin(pins[i])) return Status::InvalidArgument;
    for (size_t j = 0; j < i; ++j) if (pins[i] == pins[j]) return Status::InvalidArgument;
  }
  spi_ = config;
  halfPeriodUs_ = 500000UL / config.expect_clk_speed + (500000UL % config.expect_clk_speed != 0);
  if (!halfPeriodUs_) halfPeriodUs_ = 1;
  if (pins[0] >= 0) output(pins[0], !spi_.flags.cs_high_active);
  output(pins[1], (spi_.spi_mode & 2) != 0);
  output(pins[2], false);
  hasSpi_ = true;
  return Status::Ok;
}

void VideoTransport::spiBit(bool high) {
  const bool idle = (spi_.spi_mode & 2) != 0;
  const int clock = spi_.line_config.scl_gpio_num, data = spi_.line_config.sda_gpio_num;
  if (spi_.spi_mode & 1) {
    esp32_platform::write(clock, !idle);
    esp32_platform::write(data, high);
    esp32_platform::delayMicros(halfPeriodUs_);
    esp32_platform::write(clock, idle);
    esp32_platform::delayMicros(halfPeriodUs_);
  } else {
    esp32_platform::write(data, high);
    esp32_platform::delayMicros(halfPeriodUs_);
    esp32_platform::write(clock, !idle);
    esp32_platform::delayMicros(halfPeriodUs_);
    esp32_platform::write(clock, idle);
  }
}
void VideoTransport::spiByte(uint8_t byte, bool data) {
  const bool dc = spi_.flags.dc_zero_on_data ? !data : data;
  spiBit(dc);
  if (spi_.flags.lsb_first) for (unsigned bit = 0; bit < 8; ++bit) spiBit((byte >> bit) & 1);
  else for (unsigned bit = 0; bit < 8; ++bit) spiBit((byte >> (7 - bit)) & 1);
}
Status VideoTransport::transmitCommand(uint8_t c, const uint8_t *data, size_t bytes) {
  if (bytes && !data) return Status::InvalidArgument;
  if (commandWrite_) return commandWrite_(c, data, bytes, commandContext_);
  if (interface_ == VideoInterface::MIPI) {
    if (!io_) return Status::NotInitialized;
    return convert(esp_lcd_panel_io_tx_param(io_, c, data, bytes));
  }
  if (!hasSpi_) return Status::NotInitialized;
  const int cs = spi_.line_config.cs_gpio_num;
  if (cs >= 0) esp32_platform::write(cs, spi_.flags.cs_high_active);
  spiByte(c, false);
  for (size_t i = 0; i < bytes; ++i) spiByte(data[i], true);
  if (cs >= 0) esp32_platform::write(cs, !spi_.flags.cs_high_active);
  return Status::Ok;
}
Status VideoTransport::writeCommand(uint8_t c, const uint8_t *data, size_t bytes, void *context) {
  return static_cast<VideoTransport *>(context)->transmitCommand(c, data, bytes);
}
void VideoTransport::controllerDelay(uint32_t ms, void *context) {
  static_cast<VideoTransport *>(context)->delayMs(ms);
}

static esp_err_t configureVideoReset(int pin, gpio_num_t gpio, bool idle) {
#if NICE_GFX_NATIVE_IDF
  (void)pin;
  const esp_err_t level = gpio_set_level(gpio, idle);
  if (level != ESP_OK) return level;
  gpio_config_t config = {};
  config.pin_bit_mask = uint64_t(1) << gpio;
  config.mode = GPIO_MODE_OUTPUT;
  return gpio_config(&config);
#else
  pinMode(pin, OUTPUT);
#if __has_include(<esp32-hal-periman.h>)
  if (!perimanGetPinBus(gpio, ESP32_BUS_TYPE_GPIO)) return ESP_ERR_INVALID_STATE;
#endif
  return gpio_set_level(gpio, idle);
#endif
}

Status VideoTransport::initializeHardware(VideoController controller, const VideoPanelConfig &options,
                                          const VideoInitOverride &init, int reset,
                                          size_t width, size_t height, unsigned lanes,
                                          bool displayOnInit, bool hasDisplayPin) {
  if (!panel_ || !width || !height || width > INT16_MAX || height > INT16_MAX)
    return fail(Status::InvalidArgument);
  const auto *profile = videoControllerProfile(controller, interface_);
  if (!profile) return fail(Status::Unsupported);
  controller_ = controller; hasDisplayPin_ = hasDisplayPin;
  swapRedBlue_ = interface_ == VideoInterface::RGB && profile->noCommand &&
                 options.rgb_ele_order == LCD_RGB_ELEMENT_ORDER_BGR;
  const size_t bytes = (width * sizeof(uint16_t) + 63) & ~size_t(63);
  scratch_ = static_cast<uint16_t *>(heap_caps_aligned_alloc(64, bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
  if (!scratch_) return fail(ESP_ERR_NO_MEM);
  completed_ = xSemaphoreCreateBinary();
  if (!completed_) return fail(ESP_ERR_NO_MEM);
  esp_err_t error = ESP_OK;
#if SOC_LCD_RGB_SUPPORTED
  if (interface_ == VideoInterface::RGB) {
    esp_lcd_rgb_panel_event_callbacks_t callbacks = {};
    callbacks.on_color_trans_done = rgbDone;
    callbacks.on_vsync = rgbVsync;
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
    if(frameAtomic_)callbacks.on_frame_buf_complete=rgbFrameDone;
#endif
    error = esp_lcd_rgb_panel_register_event_callbacks(panel_, &callbacks, this);
  }
#endif
#if SOC_MIPI_DSI_SUPPORTED
  if (interface_ == VideoInterface::MIPI) {
    esp_lcd_dpi_panel_event_callbacks_t callbacks = {};
    callbacks.on_color_trans_done = dpiDone;
    esp_lcd_dpi_panel_general_cb_t scan = nullptr, frameDone = nullptr;
#if SOC_LCD_RGB_SUPPORTED
    if (scanStats_) scan = dpiVsync;
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    if (mipiAtomic_) frameDone = dpiFrameDone;
#endif
    detail::DpiFrameEvents<decltype(callbacks)>::configure(callbacks, scan, frameDone);
    error = esp_lcd_dpi_panel_register_event_callbacks(panel_, &callbacks, this);
  }
#endif
  if (error != ESP_OK) return fail(error);
  // RGB exposes a peripheral reset operation. Native DPI exposes no reset
  // handler: its external controller is reset below through GPIO or commands.
  if (interface_ == VideoInterface::RGB) {
    error = esp_lcd_panel_reset(panel_);
    if (error != ESP_OK) return fail(error);
  }
  if (reset >= 0) {
    const bool active = options.flags.reset_active_high;
    const auto gpio = static_cast<gpio_num_t>(Esp32Pin::gpioNumber(reset));
    if (!GPIO_IS_VALID_OUTPUT_GPIO(gpio)) return fail(Status::InvalidArgument);
    error = configureVideoReset(reset, gpio, !active);
    if (error != ESP_OK) return fail(error);
    delayMs(profile->resetPreMs);
    error = gpio_set_level(gpio, active);
    if (error != ESP_OK) return fail(error);
    delayMs(profile->resetActiveMs);
    error = gpio_set_level(gpio, !active);
    if (error != ESP_OK) return fail(error);
    delayMs(profile->resetIdleMs);
  } else {
    const Status resetStatus = videoReset(controller, interface_, writeCommand, controllerDelay, this);
    if (resetStatus != Status::Ok) return fail(resetStatus);
  }
  if (profile->initRequiresVideo) {
    error = esp_lcd_panel_init(panel_);
    if (error != ESP_OK) return fail(error);
  }
  Status s = videoInitialize(controller, interface_, options.bits_per_pixel, lanes,
                             options.rgb_ele_order == LCD_RGB_ELEMENT_ORDER_BGR,
                             init, writeCommand, controllerDelay, this, width, height);
  if (s != Status::Ok) return fail(s);
  if (!profile->initRequiresVideo) {
    error = esp_lcd_panel_init(panel_);
    if (error != ESP_OK) return fail(error);
  }
  // The stock EK79007 program already issues sleep-out and waits 120 ms.
  // For custom programs the requested display-on operation is still needed.
  const bool alreadyAwake = controller == VideoController::EK79007 && !init.commands;
  if (displayOnInit && !alreadyAwake && (!profile->noCommand || hasDisplayPin)) {
    s = display(true);
    if (s != Status::Ok) return fail(s);
  }
  s = startRaster(width, height, scratch_, width);
  if (s != Status::Ok) return fail(s);
  if (refreshOnDemand_ && displayOnInit) {
    s = present();
    if (s != Status::Ok) return fail(s);
  }
  return result_ = Status::Ok;
}

Status VideoTransport::command(uint8_t c, const uint8_t *data, size_t bytes) {
  if (!rasterReady()) return Status::NotInitialized;
  if (bytes && !data) return Status::InvalidArgument;
  const Status s = wait();
  if (s != Status::Ok) return s;
  if (c == 0x2A || c == 0x2B || c == 0x2C)
    return result_ = FramebufferTransport::command(c, data, bytes);
  if (bytes) return result_ = Status::Unsupported;
  if (c == 0x28 || c == 0x29) return result_ = display(c == 0x29);
  if (c == 0x20 || c == 0x21) {
    const auto *profile = videoControllerProfile(controller_, interface_);
    if (profile && profile->noCommand)
      return result_ = convert(esp_lcd_panel_invert_color(panel_, c == 0x21));
    return result_ = videoInvert(controller_, interface_, c == 0x21, writeCommand, this);
  }
  return result_ = Status::Unsupported;
}
Status VideoTransport::display(bool on) {
  const auto *profile = videoControllerProfile(controller_, interface_);
  if (!profile) return Status::Unsupported;
  // An external DISP signal gates the RGB output independently of controller
  // DCS state. Use the native engine to drive its configured active polarity.
  if (interface_ == VideoInterface::RGB && hasDisplayPin_)
    return convert(esp_lcd_panel_disp_on_off(panel_, on));
  if (profile->noCommand) return Status::Unsupported;
  return videoDisplay(controller_, interface_, on, writeCommand, controllerDelay, this);
}
bool VideoTransport::validOutputPin(int pin) const { return GPIO_IS_VALID_OUTPUT_GPIO(pin); }
void VideoTransport::output(int pin, bool high) { esp32_platform::output(pin,high); }
void VideoTransport::delayMs(uint32_t ms) { esp32_platform::delayMillis(ms); }
} // namespace nice_gfx
#endif
#endif
