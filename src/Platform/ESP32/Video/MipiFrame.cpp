#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#include "Esp32Video.h"
#if defined(CONFIG_IDF_TARGET_ESP32P4) && SOC_MIPI_DSI_SUPPORTED
#include "../../../Display/RepaintInheritance.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include <string.h>
#include <algorithm>
#include "esp_cache.h"
#include "esp_private/esp_cache_private.h"
#include "hal/cache_hal.h"
#include "esp_memory_utils.h"

namespace nice_gfx {
Status VideoTransport::waitMipiAtomicFlip(){
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_){bool retired=false;return observeMipiPresentation(true,retired);}
#endif
  if(mipiAtomicFailure_!=Status::Ok)return mipiAtomicFailure_;
  if(!mipiAtomicPending_)return Status::Ok;
  if(!mipiFrameFence_||xPortInIsrContext()||!xPortCanYield())return failMipiAtomic(Status::IoError);
  const int64_t started=esp_timer_get_time();
  while(uint32_t(mipiFrameSequence_.load(std::memory_order_acquire)-mipiFenceBaseline_)<mipiFenceCompletions_){
    const int64_t remaining=250000-(esp_timer_get_time()-started);
    if(remaining<=0){
      if(copyStats_)++copyStats_->linkTimeouts;
      return failMipiAtomic(Status::IoError);
    }
    TickType_t ticks=pdMS_TO_TICKS(uint32_t((remaining+999)/1000));if(!ticks)ticks=1;
    // The semaphore is only a wakeup. Sequence arithmetic is the fence and
    // remains correct when notifications coalesce or an ISR runs before wait.
    xSemaphoreTake(mipiFrameFence_,ticks);
  }
  if(copyStats_){++copyStats_->frameSwitches;copyStats_->linkWaitMicros+=uint64_t(esp_timer_get_time()-started);}
  const uint32_t selected=mipiFenceBaseline_+mipiFenceCompletions_;
  ++mipiSelectedSequence_;
  mipiSelectedMicros_[mipiSelectedSequence_%MipiSelectionHistory]=mipiDmaTimestamp(selected);
  mipiFront_^=1;rgbFramebuffer_=mipiFrames_[mipiFront_^1];
  ++mipiOwnershipEpoch_; // Logical ownership generation, not a VSYNC count.
  mipiAtomicPending_=false;
  return result_=Status::Ok;
}
uint32_t VideoTransport::mipiDmaTimestamp(uint32_t sequence)const{
  if(mipiFrameSequence_.load(std::memory_order_acquire)-sequence>=MipiDmaHistory-1)return 0;
  const uint32_t timestamp=mipiDmaMicros_[sequence%MipiDmaHistory].load(std::memory_order_relaxed);
  return mipiFrameSequence_.load(std::memory_order_acquire)-sequence<MipiDmaHistory-1?timestamp:0;
}
void VideoTransport::noteMipiDamage(int x,int y,size_t width,size_t height){
  if(mipiDamageFull_||!width||!height)return;
  if(x<0||y<0||width>rasterWidth()||height>rasterHeight()||
     size_t(x)>rasterWidth()-width||size_t(y)>rasterHeight()-height){
    mipiDamageFull_=true;mipiDamageCount_=0;return;
  }
  DirtyRect merged(x,y,int32_t(width),int32_t(height));
  // A declared native region normally contains every primitive. Include any
  // extra draw/fill rectangle as well, even when it exceeds the declaration.
  for(size_t i=0;i<mipiDamageCount_;){
    const auto &r=mipiDamage_[i];
    if(merged.x>=r.x&&merged.y>=r.y&&merged.x+merged.width<=r.x+r.width&&merged.y+merged.height<=r.y+r.height)return;
    if(merged.x>r.x+r.width||r.x>merged.x+merged.width||merged.y>r.y+r.height||r.y>merged.y+merged.height){++i;continue;}
    const int32_t left=merged.x<r.x?merged.x:r.x,top=merged.y<r.y?merged.y:r.y;
    const int32_t right=merged.x+merged.width>r.x+r.width?merged.x+merged.width:r.x+r.width;
    const int32_t bottom=merged.y+merged.height>r.y+r.height?merged.y+merged.height:r.y+r.height;
    merged=DirtyRect(left,top,right-left,bottom-top);
    mipiDamage_[i]=mipiDamage_[--mipiDamageCount_];i=0;
  }
  if(mipiDamageCount_==MipiMaxDamage){mipiDamageFull_=true;mipiDamageCount_=0;return;}
  mipiDamage_[mipiDamageCount_++]=merged;
}
// Candidate is intentionally a separate, parameterless SDK-pair capability.
// The general surface copy path and its SDK-FB exclusion remain unchanged.
Status VideoTransport::drainMipiFullInheritanceGdma(){
  if(!mipiFullInheritPending_)return mipiAtomicFailure_;
  if(!mipiGdmaDone_||xPortInIsrContext()||!xPortCanYield()){
    // Returning here could let a destructor release an accepted DMA's memory.
    // This is a misuse of the single-task transport; fail-stop, never recycle.
    failMipiAtomic(Status::IoError);
    for(;;){}
  }
  const int64_t started=copyStats_?esp_timer_get_time():0;
  bool timedOut=false;
  TickType_t ticks=pdMS_TO_TICKS(250);if(!ticks)ticks=1;
  // A timeout poisons this transport, but does NOT cancel DMA or grant ownership.
  // Keep draining, yielding in FreeRTOS, until the actual completion callback.
  // A permanently lost callback intentionally stalls and fails the host timeout;
  // no watchdog is fed here and no UI/CPU fallback can run past this fence.
  while(xSemaphoreTake(mipiGdmaDone_,ticks)!=pdTRUE){
    if(!timedOut){
      timedOut=true;
      if(copyStats_){++copyStats_->fullInheritGdmaTimeouts;++copyStats_->gdmaFailures;}
      failMipiAtomic(Status::IoError);
    }
  }
  mipiFullInheritPending_=false;
  if(copyStats_)copyStats_->fullInheritGdmaWaitMicros+=uint64_t(esp_timer_get_time()-started);
  return mipiAtomicFailure_;
}
Status VideoTransport::copyMipiFullInheritanceGdma(){
  const auto unsupported=[&](unsigned reason){
    if(copyStats_){copyStats_->fullInheritGdmaLastUnsupportedReason=reason;
      copyStats_->fullInheritGdmaUnsupportedMask|=uint32_t(1u<<(reason-1));
      ++copyStats_->fullInheritGdmaUnsupportedReasons[reason-1];}
    return Status::Unsupported;
  };
  if(copyStats_){
    copyStats_->fullInheritGdmaReady=mipiGdma_&&mipiGdmaDone_;
    copyStats_->fullInheritGdmaBurstBytes=64;copyStats_->fullInheritGdmaCacheLineBytes=uint16_t(ppaCacheLine_);
    copyStats_->fullInheritGdmaSourceLowBits=mipiFront_<2?uint16_t(reinterpret_cast<uintptr_t>(mipiFrames_[mipiFront_])&127u):0;
    copyStats_->fullInheritGdmaTargetLowBits=mipiFront_<2?uint16_t(reinterpret_cast<uintptr_t>(mipiFrames_[mipiFront_^1])&127u):0;
  }
#if defined(NICE_GFX_P4_MIPI_FORCE_CPU_FULL_INHERIT) && NICE_GFX_P4_MIPI_FORCE_CPU_FULL_INHERIT
  return unsupported(1);
#else
  // These are ownership errors, not a reason to write using a CPU fallback.
  if(!mipiAtomic_||mipiAtomicOpen_||mipiAtomicPending_||pending_||mipiFullInheritPending_||mipiPartialInheritPending_||
     mipiAtomicFailure_!=Status::Ok||mipiFront_>1||!panel_||
     !mipiFrames_[mipiFront_]||!mipiFrames_[mipiFront_^1]||
     mipiFrames_[mipiFront_]==mipiFrames_[mipiFront_^1]||
     rgbFramebuffer_!=mipiFrames_[mipiFront_^1])return Status::IoError;
  if(!ppaCacheLine_)return unsupported(4);
  if(!mipiGdma_)return unsupported(2);
  if(!mipiGdmaDone_)return unsupported(3);
  if(xPortInIsrContext()||!xPortCanYield())return unsupported(5);
  const size_t width=rasterWidth(),height=rasterHeight();
  if(!width||!height||width>SIZE_MAX/height/sizeof(uint16_t))return unsupported(6);
  const size_t bytes=width*height*sizeof(uint16_t);
  auto *target=mipiFrames_[mipiFront_^1];
  const auto *source=mipiFrames_[mipiFront_];
  const uintptr_t from=reinterpret_cast<uintptr_t>(source),to=reinterpret_cast<uintptr_t>(target);
  // All three constraints hold for 1024x600 SDK allocations. Other layouts use
  // the established CPU path: no expanded invalidation or cropped DMA writes.
  if(from>UINTPTR_MAX-bytes||to>UINTPTR_MAX-bytes||
     (from<to+bytes&&to<from+bytes))return Status::IoError;
  if(from%ppaCacheLine_||to%ppaCacheLine_||bytes%ppaCacheLine_)return unsupported(7);
  // This display's shared AXI memcpy channel is INSTALLED with a 64-byte burst.
  // Keep a burst guard, while accepting SDK FBs at offset64 modulo128.
  if((from&63)||(to&63)||(bytes&63))return unsupported(8);
  if(!esp_ptr_external_ram(source)||!esp_ptr_external_ram(source+width*height-1)||
     !esp_ptr_external_ram(target)||!esp_ptr_external_ram(target+width*height-1))return unsupported(9);
  const int64_t started=copyStats_?esp_timer_get_time():0;
  auto sync=[&](void *address,int flags){
    const int64_t at=copyStats_?esp_timer_get_time():0;
    const Status status=convert(esp_cache_msync(address,bytes,flags));
    if(copyStats_){++copyStats_->cacheSyncCalls;copyStats_->cacheSyncBytes+=bytes;
      copyStats_->fullInheritGdmaSyncMicros+=uint64_t(esp_timer_get_time()-at);}
    return status;
  };
  // Preserve all dirty CPU cache lines before DMA; flush the old inactive image
  // too so a later dirty eviction cannot overwrite the incoming DMA image.
  Status status=sync(const_cast<uint16_t*>(source),ESP_CACHE_MSYNC_FLAG_DIR_C2M);
  if(status==Status::Ok)status=sync(target,ESP_CACHE_MSYNC_FLAG_DIR_C2M);
  if(status!=Status::Ok)return status;
  while(xSemaphoreTake(mipiGdmaDone_,0)==pdTRUE){}
  if(copyStats_)++copyStats_->fullInheritGdmaAttempts;
  mipiFullInheritPending_=true;
  const esp_err_t accepted=esp_async_memcpy(mipiGdma_,target,const_cast<uint16_t*>(source),bytes,gdmaDone,mipiGdmaDone_);
  if(accepted!=ESP_OK){
    // The API did not accept this request. There is no DMA source lifetime to
    // fence, and the untouched target is safe for the original CPU inheritance.
    mipiFullInheritPending_=false;
    if(copyStats_){++copyStats_->fullInheritGdmaRejected;++copyStats_->gdmaFailures;}
    return Status::Unsupported;
  }
  status=drainMipiFullInheritanceGdma();
  // Always invalidate only after completion, including a late completion after
  // timeout. Failure remains poisoned and no following painter is permitted.
  const Status synced=sync(target,ESP_CACHE_MSYNC_FLAG_DIR_M2C);
  if(status==Status::Ok)status=synced;
  if(status==Status::Ok&&!mipiFullInheritVerified_){
    const int64_t at=copyStats_?esp_timer_get_time():0;
    const bool mismatch=memcmp(target,source,bytes)!=0;
    if(copyStats_)copyStats_->fullInheritGdmaVerifyMicros+=uint64_t(esp_timer_get_time()-at);
    if(mismatch){
      if(copyStats_){++copyStats_->fullInheritGdmaVerificationFailures;
        ++copyStats_->gdmaVerificationFailures;++copyStats_->gdmaFailures;}
      status=Status::IoError;
    }else mipiFullInheritVerified_=true;
  }
  if(copyStats_){
    copyStats_->fullInheritGdmaMicros+=uint64_t(esp_timer_get_time()-started);
    if(status==Status::Ok){++copyStats_->fullInheritGdmaTransfers;
      ++copyStats_->gdmaTransfers;copyStats_->gdmaPixels+=bytes/2;}
  }
  // Caller permanently poisons atomic ownership on any accepted-copy error.
  return status;
#endif
}

bool IRAM_ATTR VideoTransport::partialInheritPpaDone(ppa_client_handle_t,
    ppa_event_data_t*,void *context){return complete(context);}

Status VideoTransport::drainMipiPartialInheritancePpa(){
  if(!mipiPartialInheritPending_)return mipiAtomicFailure_;
  if(!mipiPartialInheritDone_||xPortInIsrContext()||!xPortCanYield()){
    failMipiAtomic(Status::IoError);for(;;){} // Accepted DMA cannot be cancelled by returning.
  }
  const int64_t started=copyStats_?esp_timer_get_time():0;
  bool timedOut=false;TickType_t ticks=pdMS_TO_TICKS(250);if(!ticks)ticks=1;
  while(xSemaphoreTake(mipiPartialInheritDone_,ticks)!=pdTRUE){
    if(!timedOut){timedOut=true;
      if(copyStats_){++copyStats_->partialInheritPpaTimeouts;++copyStats_->ppaFailures;}
      failMipiAtomic(Status::IoError);
    }
  }
  mipiPartialInheritPending_=false;
  if(copyStats_)copyStats_->partialInheritPpaWaitMicros+=uint64_t(esp_timer_get_time()-started);
  return mipiAtomicFailure_;
}

Status VideoTransport::copyMipiPartialInheritancePpa(const DirtyRect &r){
#if !NICE_GFX_P4_MIPI_PARTIAL_INHERIT_PPA || !NICE_GFX_P4_RENDER_SDK_SUPPORTED
  (void)r;return Status::Unsupported;
#else
  // Only beginFrame's already-fenced SDK pair may enter this capability.
  // Do not relax the independent-surface copy API's SDK allocation exclusion.
  if(!mipiAtomic_||mipiAtomicOpen_||mipiAtomicPending_||pending_||mipiFullInheritPending_||
     mipiPartialInheritPending_||mipiAtomicFailure_!=Status::Ok||mipiFront_>1||!panel_||
     !mipiFrames_[mipiFront_]||!mipiFrames_[mipiFront_^1]||
     mipiFrames_[mipiFront_]==mipiFrames_[mipiFront_^1]||
     rgbFramebuffer_!=mipiFrames_[mipiFront_^1])return Status::IoError;
  const size_t width=rasterWidth(),height=rasterHeight();
  if(!width||!height||width>SIZE_MAX/height/2||r.x<0||r.y<0||r.width<=0||r.height<=0||
     size_t(r.width)>width||size_t(r.height)>height||size_t(r.x)>width-size_t(r.width)||
     size_t(r.y)>height-size_t(r.height))return Status::IoError;
  const size_t pixels=size_t(r.width)*size_t(r.height),bytes=width*height*2;
  if((r.x==0&&r.y==0&&size_t(r.width)==width&&size_t(r.height)==height)||
     pixels<NICE_GFX_P4_MIPI_PARTIAL_INHERIT_MIN_PIXELS||r.width<128||r.height<2||
     width>0x3FFF||height>0x3FFF||!mipiPartialInheritPpa_||!mipiPartialInheritDone_||
     !ppaCacheLine_||xPortInIsrContext()||!xPortCanYield())return Status::Unsupported;
#if defined(CONFIG_SECURE_FLASH_ENC_ENABLED) && CONFIG_SECURE_FLASH_ENC_ENABLED
  return Status::Unsupported; // SDK documents PSRAM SRM as unsupported with flash encryption.
#endif
  auto *back=mipiFrames_[mipiFront_^1];const auto *front=mipiFrames_[mipiFront_];
  const uintptr_t from=reinterpret_cast<uintptr_t>(front),to=reinterpret_cast<uintptr_t>(back);
  if(from>UINTPTR_MAX-bytes||to>UINTPTR_MAX-bytes||(from<to+bytes&&to<from+bytes))return Status::IoError;
  if(from%ppaCacheLine_||to%ppaCacheLine_||bytes%ppaCacheLine_||(width*2)%ppaCacheLine_||
     !esp_ptr_external_ram(front)||!esp_ptr_external_ram(front+width*height-1)||
     !esp_ptr_external_ram(back)||!esp_ptr_external_ram(back+width*height-1))return Status::Unsupported;
#if NICE_GFX_P4_MIPI_PARTIAL_BOUNDARY_GUARD
  // This helper submits only RGB565 identity SRM. Both supported MB sizes are
  // conservatively covered; mode is not read or forced. No DMA is accepted yet.
  if(ppaRgb565IdentityHasUnsafeTail(size_t(r.width),size_t(r.height))){
    if(copyStats_)++copyStats_->partialInheritPpaBoundaryRejects;
    return Status::Unsupported; // Original caller owns the fenced CPU fallback.
  }
#endif
  // Match the SDK SRM's complete-row input C2M and output M2C window.
  // A whole allocated frame is passed to PPA; crop offsets never pretend an
  // interior pointer owns width*height bytes beyond its allocation.
  const size_t offset=size_t(r.y)*width,windowBytes=size_t(r.height)*width*2;
  auto *targetRows=back+offset;const auto *sourceRows=front+offset;
  const int64_t started=copyStats_?esp_timer_get_time():0;
  const auto sync=[&](void *address,int flags){
    const int64_t at=copyStats_?esp_timer_get_time():0;
    const Status s=convert(esp_cache_msync(address,windowBytes,flags));
    if(copyStats_){++copyStats_->cacheSyncCalls;copyStats_->cacheSyncBytes+=windowBytes;
      copyStats_->partialInheritPpaSyncMicros+=uint64_t(esp_timer_get_time()-at);}
    return s;
  };
  const auto finish=[&](Status s){if(copyStats_)copyStats_->partialInheritPpaMicros+=uint64_t(esp_timer_get_time()-started);return s;};
  Status status=sync(const_cast<uint16_t*>(sourceRows),ESP_CACHE_MSYNC_FLAG_DIR_C2M);
  if(status==Status::Ok)status=sync(targetRows,ESP_CACHE_MSYNC_FLAG_DIR_C2M);
  if(status!=Status::Ok)return finish(status);
  ppa_srm_oper_config_t operation={};
  operation.in.buffer=front;operation.in.pic_w=width;operation.in.pic_h=height;
  operation.in.block_offset_x=r.x;operation.in.block_offset_y=r.y;
  operation.in.block_w=r.width;operation.in.block_h=r.height;operation.in.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
  operation.out.buffer=back;operation.out.buffer_size=bytes;operation.out.pic_w=width;operation.out.pic_h=height;
  operation.out.block_offset_x=r.x;operation.out.block_offset_y=r.y;operation.out.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
  operation.rotation_angle=PPA_SRM_ROTATION_ANGLE_0;operation.scale_x=operation.scale_y=1.0f;
  operation.mode=PPA_TRANS_MODE_NON_BLOCKING;operation.user_data=mipiPartialInheritDone_;
  while(xSemaphoreTake(mipiPartialInheritDone_,0)==pdTRUE){}
  if(copyStats_)++copyStats_->partialInheritPpaAttempts;
  mipiPartialInheritPending_=true;
  const esp_err_t accepted=ppa_do_scale_rotate_mirror(mipiPartialInheritPpa_,&operation);
  if(accepted!=ESP_OK){
    // The supported SDKs validate first, or remove/recycle a failed enqueue.
    // No non-OK return owns this transaction. Only documented rejections may
    // fall back; unexpected errors still poison the atomic transport.
    mipiPartialInheritPending_=false;
    if(copyStats_){++copyStats_->partialInheritPpaRejected;++copyStats_->ppaFailures;}
    return finish(accepted==ESP_ERR_INVALID_ARG||accepted==ESP_FAIL?Status::Unsupported:Status::IoError);
  }
  status=drainMipiPartialInheritancePpa();
  const Status synced=sync(targetRows,ESP_CACHE_MSYNC_FLAG_DIR_M2C);
  if(status==Status::Ok)status=synced;
  if(status==Status::Ok&&!mipiPartialInheritVerified_){
    const int64_t at=copyStats_?esp_timer_get_time():0;bool mismatch=false;
    for(int32_t row=0;row<r.height&&!mismatch;++row){const size_t index=size_t(r.y+row)*width+size_t(r.x);
      mismatch=memcmp(back+index,front+index,size_t(r.width)*2)!=0;}
    if(copyStats_)copyStats_->partialInheritPpaVerifyMicros+=uint64_t(esp_timer_get_time()-at);
    if(mismatch){status=Status::IoError;if(copyStats_){++copyStats_->partialInheritPpaVerificationFailures;++copyStats_->ppaVerificationFailures;++copyStats_->ppaFailures;}}
    else mipiPartialInheritVerified_=true;
  }
  if(status==Status::Ok&&copyStats_){++copyStats_->partialInheritPpaTransfers;
    copyStats_->partialInheritPpaPixels+=pixels;++copyStats_->ppaTransfers;copyStats_->ppaPixels+=pixels;}
  return finish(status);
#endif
}

Status VideoTransport::queueMipiInheritancePrefetch(const DirtyRect &r,size_t index){
#if !NICE_GFX_P4_MIPI_INHERIT_PREFETCH || !NICE_GFX_P4_MIPI_PARTIAL_INHERIT_PPA || !NICE_GFX_P4_RENDER_SDK_SUPPORTED
  (void)r;(void)index;return Status::Unsupported;
#else
  if(!mipiPartialInheritVerified_||mipiPrefetchActive_||mipiPrefetchReady_||index>=MipiMaxDamage||
     mipiInitCore_!=1||xPortInIsrContext()||!xPortCanYield()||xPortGetCoreID()!=1||xTaskGetCoreID(nullptr)!=1)return Status::Unsupported;
  // Only beginFrame's already-fenced SDK pair may enter this capability.
  // Do not relax the independent-surface copy API's SDK allocation exclusion.
  if(!mipiAtomic_||mipiAtomicOpen_||mipiAtomicPending_||pending_||mipiFullInheritPending_||
     mipiPartialInheritPending_||mipiAtomicFailure_!=Status::Ok||mipiFront_>1||!panel_||
     !mipiFrames_[mipiFront_]||!mipiFrames_[mipiFront_^1]||
     mipiFrames_[mipiFront_]==mipiFrames_[mipiFront_^1]||
     rgbFramebuffer_!=mipiFrames_[mipiFront_^1])return Status::IoError;
  const size_t width=rasterWidth(),height=rasterHeight();
  if(!width||!height||width>SIZE_MAX/height/2||r.x<0||r.y<0||r.width<=0||r.height<=0||
     size_t(r.width)>width||size_t(r.height)>height||size_t(r.x)>width-size_t(r.width)||
     size_t(r.y)>height-size_t(r.height))return Status::IoError;
  const size_t pixels=size_t(r.width)*size_t(r.height),bytes=width*height*2;
  if((r.x==0&&r.y==0&&size_t(r.width)==width&&size_t(r.height)==height)||
     pixels<NICE_GFX_P4_MIPI_PARTIAL_INHERIT_MIN_PIXELS||r.width<128||r.height<2||
     width>0x3FFF||height>0x3FFF||!mipiPartialInheritPpa_||!mipiPartialInheritDone_||
     !ppaCacheLine_||xPortInIsrContext()||!xPortCanYield())return Status::Unsupported;
#if defined(CONFIG_SECURE_FLASH_ENC_ENABLED) && CONFIG_SECURE_FLASH_ENC_ENABLED
  return Status::Unsupported; // SDK documents PSRAM SRM as unsupported with flash encryption.
#endif
  auto *back=mipiFrames_[mipiFront_^1];const auto *front=mipiFrames_[mipiFront_];
  const uintptr_t from=reinterpret_cast<uintptr_t>(front),to=reinterpret_cast<uintptr_t>(back);
  if(from>UINTPTR_MAX-bytes||to>UINTPTR_MAX-bytes||(from<to+bytes&&to<from+bytes))return Status::IoError;
  if(from%ppaCacheLine_||to%ppaCacheLine_||bytes%ppaCacheLine_||(width*2)%ppaCacheLine_||
     !esp_ptr_external_ram(front)||!esp_ptr_external_ram(front+width*height-1)||
     !esp_ptr_external_ram(back)||!esp_ptr_external_ram(back+width*height-1))return Status::Unsupported;
  // Match the SDK SRM's complete-row input C2M and output M2C window.
  // A whole allocated frame is passed to PPA; crop offsets never pretend an
  // interior pointer owns width*height bytes beyond its allocation.
  const size_t offset=size_t(r.y)*width,windowBytes=size_t(r.height)*width*2;
  auto *targetRows=back+offset;const auto *sourceRows=front+offset;
  const int64_t started=copyStats_?esp_timer_get_time():0;
  const auto sync=[&](void *address,int flags){
    const int64_t at=copyStats_?esp_timer_get_time():0;
    const Status s=convert(esp_cache_msync(address,windowBytes,flags));
    if(copyStats_){++copyStats_->cacheSyncCalls;copyStats_->cacheSyncBytes+=windowBytes;
      copyStats_->partialInheritPpaSyncMicros+=uint64_t(esp_timer_get_time()-at);}
    return s;
  };
  const auto finish=[&](Status s){if(copyStats_){const uint64_t elapsed=uint64_t(esp_timer_get_time()-started);copyStats_->partialInheritPpaMicros+=elapsed;copyStats_->inheritMicros+=elapsed;copyStats_->inheritPrefetchSubmitMicros+=elapsed;}return s;};
  Status status=sync(const_cast<uint16_t*>(sourceRows),ESP_CACHE_MSYNC_FLAG_DIR_C2M);
  if(status==Status::Ok)status=sync(targetRows,ESP_CACHE_MSYNC_FLAG_DIR_C2M);
  if(status!=Status::Ok)return finish(status);
  ppa_srm_oper_config_t operation={};
  operation.in.buffer=front;operation.in.pic_w=width;operation.in.pic_h=height;
  operation.in.block_offset_x=r.x;operation.in.block_offset_y=r.y;
  operation.in.block_w=r.width;operation.in.block_h=r.height;operation.in.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
  operation.out.buffer=back;operation.out.buffer_size=bytes;operation.out.pic_w=width;operation.out.pic_h=height;
  operation.out.block_offset_x=r.x;operation.out.block_offset_y=r.y;operation.out.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
  operation.rotation_angle=PPA_SRM_ROTATION_ANGLE_0;operation.scale_x=operation.scale_y=1.0f;
  operation.mode=PPA_TRANS_MODE_NON_BLOCKING;operation.user_data=mipiPartialInheritDone_;
  while(xSemaphoreTake(mipiPartialInheritDone_,0)==pdTRUE){}
  if(copyStats_){++copyStats_->partialInheritPpaAttempts;++copyStats_->inheritPrefetchAttempts;}
  // Record all accepted-lease metadata BEFORE the SDK may callback.
  mipiPrefetchRect_=r;mipiPrefetchIndex_=index;mipiPrefetchGeneration_=mipiOwnershipEpoch_;
  mipiPrefetchSource_=front;mipiPrefetchTarget_=back;mipiPrefetchRows_=targetRows;mipiPrefetchRowBytes_=windowBytes;
  mipiPrefetchStarted_=esp_timer_get_time();mipiPrefetchActive_=true;
  mipiPartialInheritPending_=true;
  const esp_err_t accepted=ppa_do_scale_rotate_mirror(mipiPartialInheritPpa_,&operation);
  if(accepted!=ESP_OK){
    // The supported SDKs validate first, or remove/recycle a failed enqueue.
    // No non-OK return owns this transaction. Only documented rejections may
    // fall back; unexpected errors still poison the atomic transport.
    mipiPartialInheritPending_=false;mipiPrefetchActive_=false;
    if(copyStats_){++copyStats_->partialInheritPpaRejected;++copyStats_->ppaFailures;++copyStats_->inheritPrefetchRejected;}
    return finish(accepted==ESP_ERR_INVALID_ARG||accepted==ESP_FAIL?Status::Unsupported:Status::IoError);
  }
  if(copyStats_){++copyStats_->inheritPrefetchAccepted;copyStats_->inheritPrefetchPending=true;}
  return finish(Status::Ok);
#endif
}

Status VideoTransport::startMipiInheritancePrefetch(){
#if !NICE_GFX_P4_MIPI_INHERIT_PREFETCH
  return Status::Ok;
#else
  // The caller has already completed the original one/two-callback flip
  // fence. No SDK submission is ever initiated by the ISR callback.
  if(!mipiAtomic_||mipiAtomicOpen_||mipiAtomicPending_||mipiAtomicFailure_!=Status::Ok||
     mipiStaleFull_||!mipiStaleCount_||mipiStaleCount_>MipiMaxDamage||
     mipiPrefetchActive_||mipiPrefetchReady_||!mipiPartialInheritVerified_||
     mipiInitCore_!=1||xPortInIsrContext()||!xPortCanYield()||
     xPortGetCoreID()!=1||xTaskGetCoreID(nullptr)!=1)return Status::Ok;
  size_t selected=MipiMaxDamage;uint64_t maximum=0;
  for(size_t i=0;i<mipiStaleCount_;++i){const auto &r=mipiStaleDamage_[i];
    if(r.x<0||r.y<0||r.width<128||r.height<2||
       size_t(r.width)>rasterWidth()||size_t(r.height)>rasterHeight()||
       size_t(r.x)>rasterWidth()-size_t(r.width)||size_t(r.y)>rasterHeight()-size_t(r.height))continue;
    const uint64_t pixels=uint64_t(r.width)*uint64_t(r.height);
    if(pixels<NICE_GFX_P4_MIPI_PARTIAL_INHERIT_MIN_PIXELS||
       (r.x==0&&r.y==0&&size_t(r.width)==rasterWidth()&&size_t(r.height)==rasterHeight()))continue;
    if(pixels>maximum){maximum=pixels;selected=i;}
  }
  if(selected==MipiMaxDamage)return Status::Ok;
  const Status status=queueMipiInheritancePrefetch(mipiStaleDamage_[selected],selected);
  return status==Status::Unsupported?Status::Ok:status==Status::Ok?Status::Ok:failMipiAtomic(status);
#endif
}

Status VideoTransport::drainMipiInheritancePrefetch(){
#if !NICE_GFX_P4_MIPI_INHERIT_PREFETCH
  return Status::Ok;
#else
  if(!mipiPrefetchActive_)return Status::Ok;
  const int64_t started=copyStats_?esp_timer_get_time():0;
  // This independently tracks an ACCEPTED source/destination lease even when
  // wait()/abort() would otherwise early-return an atomic display failure.
  // The existing drain poisons on timeout but does not release pending until
  // a real completion arrives. A never-completing request never frees FBs.
  Status status=drainMipiPartialInheritancePpa();
  const int64_t syncStarted=copyStats_?esp_timer_get_time():0;
  const Status synced=convert(esp_cache_msync(mipiPrefetchRows_,mipiPrefetchRowBytes_,ESP_CACHE_MSYNC_FLAG_DIR_M2C));
  if(copyStats_){const uint64_t elapsed=uint64_t(esp_timer_get_time()-syncStarted);
    ++copyStats_->cacheSyncCalls;copyStats_->cacheSyncBytes+=mipiPrefetchRowBytes_;
    copyStats_->partialInheritPpaSyncMicros+=elapsed;copyStats_->inheritPrefetchPostSyncMicros+=elapsed;}
  if(status==Status::Ok)status=synced;
  // Validate the lease token after quiescence, before allowing any writer.
  if(mipiPrefetchGeneration_!=mipiOwnershipEpoch_||mipiPrefetchSource_!=mipiFrames_[mipiFront_]||
     mipiPrefetchTarget_!=mipiFrames_[mipiFront_^1]||rgbFramebuffer_!=mipiPrefetchTarget_)
    status=Status::IoError;
  mipiPrefetchActive_=false;mipiPrefetchReady_=status==Status::Ok;
  if(copyStats_){copyStats_->inheritPrefetchPending=false;
    copyStats_->inheritPrefetchDrainMicros+=uint64_t(esp_timer_get_time()-started);
    copyStats_->partialInheritPpaMicros+=uint64_t(esp_timer_get_time()-started);
    copyStats_->inheritMicros+=uint64_t(esp_timer_get_time()-started);
    copyStats_->inheritPrefetchLifetimeMicros+=uint64_t(esp_timer_get_time()-mipiPrefetchStarted_);
    if(status==Status::Ok){const uint64_t pixels=mipiPrefetchRect_.pixels();
      ++copyStats_->inheritPrefetchCompleted;copyStats_->inheritPrefetchPixels+=pixels;
      ++copyStats_->partialInheritPpaTransfers;copyStats_->partialInheritPpaPixels+=pixels;
      ++copyStats_->ppaTransfers;copyStats_->ppaPixels+=pixels;copyStats_->inheritedPixels+=pixels;}}
  if(status!=Status::Ok){mipiPrefetchReady_=false;mipiStaleFull_=true;mipiStaleCount_=0;return failMipiAtomic(status);}
  return Status::Ok;
#endif
}

Status VideoTransport::inheritMipiAtomicRect(const DirtyRect &r){
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return failMipiAtomic(Status::IoError);
#endif
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(!mipiPresentationBound_)
#endif
  retainedTags_.written(mipiFront_^1,r);
  const int64_t started=copyStats_?esp_timer_get_time():0;
  const bool full=r.x==0&&r.y==0&&size_t(r.width)==rasterWidth()&&size_t(r.height)==rasterHeight();
  if(full){
    const Status accelerated=copyMipiFullInheritanceGdma();
    if(accelerated!=Status::Unsupported){
      if(copyStats_){copyStats_->inheritMicros+=uint64_t(esp_timer_get_time()-started);
        if(accelerated==Status::Ok)copyStats_->inheritedPixels+=uint64_t(r.width)*r.height;}
      return accelerated;
    }
    if(copyStats_)++copyStats_->fullInheritCpuTransfers;
  }else{
    const Status accelerated=copyMipiPartialInheritancePpa(r);
    if(accelerated!=Status::Unsupported){
      if(copyStats_){copyStats_->inheritMicros+=uint64_t(esp_timer_get_time()-started);
        if(accelerated==Status::Ok)copyStats_->inheritedPixels+=uint64_t(r.width)*r.height;}
      return accelerated;
    }
#if SOC_PPA_SUPPORTED && NICE_GFX_P4_MIPI_PARTIAL_INHERIT_PPA && ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(6,1,1)
    // beginMipiAtomicFrame has retired the prior submission. Use the same
    // blocking, cache-synchronized PPA copy as a decoded native image.
    if(!swapRedBlue_ && mipiFront_<2 && rgbFramebuffer_==mipiFrames_[mipiFront_^1]){
      const auto *front=mipiFrames_[mipiFront_]+size_t(r.y)*rasterWidth()+size_t(r.x);
      const PixelView source(front,size_t(r.width),size_t(r.height),rasterWidth(),PixelOrder::Native);
      if(copyWithPpa(r.x,r.y,source,true)){
        if(copyStats_){const uint64_t pixels=r.pixels();++copyStats_->partialInheritPpaTransfers;
          copyStats_->partialInheritPpaPixels+=pixels;copyStats_->inheritedPixels+=pixels;
          copyStats_->inheritMicros+=uint64_t(esp_timer_get_time()-started);}
        return Status::Ok;
      }
    }
#endif
    if(copyStats_)++copyStats_->partialInheritPpaCpuTransfers;
  }
  auto *back=rgbFramebuffer_+size_t(r.y)*rasterWidth()+size_t(r.x);
  const auto *front=mipiFrames_[mipiFront_]+size_t(r.y)*rasterWidth()+size_t(r.x);
  if(size_t(r.width)==rasterWidth())memcpy(back,front,size_t(r.width)*size_t(r.height)*2);
  else for(int32_t row=0;row<r.height;++row)
    memcpy(back+size_t(row)*rasterWidth(),front+size_t(row)*rasterWidth(),size_t(r.width)*2);
  // Clean inherited CPU stores before PPA/GDMA can touch a shared cache line.
  // Including the unchanged gaps between these rows is safe on the inactive FB.
  const size_t bytes=((size_t(r.height)-1)*rasterWidth()+size_t(r.width))*2;
  const Status s=convert(esp_cache_msync(back,bytes,
    ESP_CACHE_MSYNC_FLAG_DIR_C2M|ESP_CACHE_MSYNC_FLAG_UNALIGNED));
  if(copyStats_){const uint64_t pixels=uint64_t(r.width)*r.height;
    copyStats_->inheritedPixels+=pixels;copyStats_->cpuPixels+=pixels;
    copyStats_->inheritMicros+=uint64_t(esp_timer_get_time()-started);
    ++copyStats_->cacheSyncCalls;copyStats_->cacheSyncBytes+=bytes;}
  return s;
}
Status VideoTransport::beginMipiAtomicFrame(bool explicitFrame,const DirtyRect *regions,size_t count,bool repaint){
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return beginMipiPresentationLegacy(explicitFrame,regions,count,repaint);
#endif
  const Status inherited=drainMipiInheritancePrefetch();if(inherited!=Status::Ok)return inherited;
  if(mipiAtomicFailure_!=Status::Ok)return mipiAtomicFailure_;
  if(!panel_||!rasterReady()||!mipiFrames_[0]||!mipiFrames_[1])return Status::NotInitialized;
  if(count&&!regions)return Status::InvalidArgument;
  const bool bounded=count&&count<=MipiMaxDamage;
  if(bounded)for(size_t i=0;i<count;++i){const auto &r=regions[i];
    if(r.x<0||r.y<0||r.width<=0||r.height<=0||size_t(r.width)>rasterWidth()||size_t(r.height)>rasterHeight()||
       size_t(r.x)>rasterWidth()-size_t(r.width)||size_t(r.y)>rasterHeight()-size_t(r.height))return Status::InvalidArgument;
  }
  if(mipiAtomicOpen_){
    if(explicitFrame){mipiAtomicExplicit_=true;
      if(!bounded){mipiDamageFull_=true;mipiDamageCount_=0;}
      else for(size_t i=0;i<count;++i)noteMipiDamage(regions[i].x,regions[i].y,size_t(regions[i].width),size_t(regions[i].height));
    }
    return Status::Ok;
  }
  Status s=wait();if(s==Status::Ok)s=waitMipiAtomicFlip();if(s!=Status::Ok)return s;
  rgbFramebuffer_=mipiFrames_[mipiFront_^1];
  // After a successful flip, the old front differs from the latest front only
  // inside the last frame's conservative damage. Copy all of that damage;
  // unlike stale-minus-new, this never assumes the next paint fully replaces it.
  const DirtyRect full(0,0,int32_t(rasterWidth()),int32_t(rasterHeight()));
  bool planned=false;
#if NICE_GFX_FRAME_REPAINT_INHERIT
  // Only the explicit, idle, fully-replacing Renderer contract may subtract.
  // Both original wait/fence calls above completed before acquiring this back.
  if(repaint&&explicitFrame&&bounded){
    const int64_t at=copyStats_?esp_timer_get_time():0;
    DirtyRect needed[32];size_t neededCount=0;
    const DirtyRect *stale=mipiStaleFull_?&full:mipiStaleDamage_;
    const size_t staleCount=mipiStaleFull_?1:mipiStaleCount_;
    planned=detail::subtractRepaint(stale,staleCount,regions,count,rasterWidth(),rasterHeight(),needed,neededCount);
    if(copyStats_)copyStats_->repaintInheritPlanMicros+=uint64_t(esp_timer_get_time()-at);
    if(planned){
      uint64_t before=0,after=0;for(size_t i=0;i<staleCount;++i)before+=stale[i].pixels();
      for(size_t i=0;i<neededCount;++i)after+=needed[i].pixels();
      for(size_t i=0;i<neededCount&&s==Status::Ok;++i)s=inheritMipiAtomicRect(needed[i]);
      if(copyStats_){++copyStats_->repaintInheritFrames;copyStats_->repaintInheritFragments+=neededCount;
        copyStats_->repaintInheritSkippedPixels+=before-after;}
    }else if(copyStats_)++copyStats_->repaintInheritFallbackFrames;
  }
#else
  (void)repaint;
#endif
  if(!planned){
    bool useVerifiedFull=false;
#if NICE_GFX_P4_MIPI_NO_PPA_FULL_INHERIT && !NICE_GFX_P4_MIPI_INHERIT_PREFETCH && \
    !(defined(NICE_GFX_P4_MIPI_FORCE_CPU_FULL_INHERIT) && NICE_GFX_P4_MIPI_FORCE_CPU_FULL_INHERIT)
    if(!mipiStaleFull_&&mipiStaleCount_&&mipiStaleCount_<=MipiMaxDamage){
      // The prior full copy verified this fixed SDK pair. Copying unchanged
      // pixels too is conservative: no damage is subtracted or skipped.
      useVerifiedFull=explicitFrame&&bounded&&mipiDirectSdkDpi_&&mipiAtomic_&&
        !mipiPpaConfigured_&&!ppaCopy_&&!ppaFill_&&!mipiPartialInheritPpa_&&
        mipiFullInheritVerified_&&mipiGdma_&&mipiGdmaDone_&&ppaCacheLine_==64&&
        rasterWidth()==1024&&rasterHeight()==600&&!swapRedBlue_&&
        !mipiPrefetchActive_&&!mipiPrefetchReady_&&!mipiFullInheritPending_&&!mipiPartialInheritPending_&&
        !pending_&&!mipiAtomicPending_&&mipiFront_<2&&
        mipiFrames_[0]!=mipiFrames_[1]&&rgbFramebuffer_==mipiFrames_[mipiFront_^1]&&
        !((reinterpret_cast<uintptr_t>(mipiFrames_[0])|reinterpret_cast<uintptr_t>(mipiFrames_[1]))&63u)&&
        esp_ptr_external_ram(mipiFrames_[0])&&esp_ptr_external_ram(mipiFrames_[0]+1024*600-1)&&
        esp_ptr_external_ram(mipiFrames_[1])&&esp_ptr_external_ram(mipiFrames_[1]+1024*600-1);
      if(copyStats_){if(useVerifiedFull)++copyStats_->noPpaFullInheritSelections;
        else ++copyStats_->noPpaFullInheritIneligible;}
    }
#endif
    // Reuse the existing full-copy validation, accepted-DMA drain, cache sync,
    // rejection CPU fallback and error propagation. Never invent a new fence.
    if(mipiStaleFull_||useVerifiedFull)s=inheritMipiAtomicRect(full);
    else for(size_t i=0;i<mipiStaleCount_&&s==Status::Ok;++i){const auto &r=mipiStaleDamage_[i];
#if NICE_GFX_P4_MIPI_INHERIT_PREFETCH
      if(mipiPrefetchReady_&&i==mipiPrefetchIndex_&&mipiPrefetchGeneration_==mipiOwnershipEpoch_&&
         mipiPrefetchSource_==mipiFrames_[mipiFront_]&&mipiPrefetchTarget_==rgbFramebuffer_&&
         r.x==mipiPrefetchRect_.x&&r.y==mipiPrefetchRect_.y&&r.width==mipiPrefetchRect_.width&&r.height==mipiPrefetchRect_.height){
        if(copyStats_)++copyStats_->inheritPrefetchConsumed;continue;}
#endif
      s=inheritMipiAtomicRect(r);}}
  mipiPrefetchReady_=false;
  if(s!=Status::Ok)return failMipiAtomic(s);
  if(!retainedAcquiring_)retainedTags_.ordinaryDamage(mipiFront_^1,bounded?regions:nullptr,bounded?count:0);
  // An abort must restore the whole back buffer. After a successful implicit
  // frame, only writes recorded by drawFillRect/drawPixelView need inheriting.
  // Mapping that frame or exceeding the bounded journal promotes it to full.
  mipiStaleFull_=true;mipiStaleCount_=0;
  mipiDamageFull_=explicitFrame&&!bounded;mipiDamageCount_=0;
  if(!mipiDamageFull_)for(size_t i=0;i<count;++i)
    noteMipiDamage(regions[i].x,regions[i].y,size_t(regions[i].width),size_t(regions[i].height));
  mipiAtomicOpen_=true;mipiAtomicExplicit_=explicitFrame;
  mipiFrame_=true;mipiBatch_=false;
  return result_=Status::Ok;
}
bool VideoTransport::canDelegateMipiSdkFlush(size_t bytes) const {
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return delegateMipiPresentationFlush(bytes);
#endif
#if !NICE_GFX_P4_MIPI_DELEGATE_SDK_FLUSH || \
    !NICE_GFX_P4_MIPI_SDK_FLUSH_AUDITED || \
    !CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_ENABLE || \
    !NICE_GFX_TARGET_ESP32P4X
  (void)bytes;return false;
#else
  // Both audited SDKs write back an SDK-owned framebuffer before selecting it.
  // The build identifies the inspected LCD source or binary archive.
  // Unknown transports, SDKs, flags, geometry, pointer provenance or ranges
  // continue through the original checked full C2M call in commitFrame.
  if(interface_!=VideoInterface::MIPI||!mipiDirectSdkDpi_||!mipiAtomic_||!mipiAtomicOpen_||
     mipiAtomicPending_||pending_||mipiFullInheritPending_||mipiPartialInheritPending_||
     mipiAtomicFailure_!=Status::Ok||mipiFront_>1||!panel_||swapRedBlue_||
     !mipiFrames_[0]||!mipiFrames_[1]||mipiFrames_[0]==mipiFrames_[1]||
     rgbFramebuffer_!=mipiFrames_[mipiFront_^1]||
     xPortInIsrContext()||!xPortCanYield()||mipiInitCore_!=1||
     xPortGetCoreID()!=1||xTaskGetCoreID(nullptr)!=1)return false;
  const size_t width=rasterWidth(),height=rasterHeight();
  if(!width||!height||width>INT16_MAX||height>INT16_MAX||width>SIZE_MAX/height/2||
     bytes!=width*height*2||!bytes)return false;
  const uintptr_t address=reinterpret_cast<uintptr_t>(rgbFramebuffer_);
  if(address>UINT32_MAX||bytes>UINT32_MAX||address>UINT32_MAX-bytes||
     address%64||bytes%64||!esp_ptr_external_ram(rgbFramebuffer_)||
     !esp_ptr_external_ram(reinterpret_cast<const void*>(address+bytes-1)))return false;
  uint32_t level=0,id=0;
  // The very same read-only range validation called by esp_cache_msync.
  // Fixed flags are C2M|UNALIGNED (6), data type; all other esp_err branches
  // are excluded. HAL writeback failure is an SDK assert, not a lost error.
  return cache_hal_vaddr_to_cache_level_id(uint32_t(address),uint32_t(bytes),&level,&id)&&
    level==2&&cache_hal_get_cache_line_size(level,CACHE_TYPE_DATA)==64;
#endif
}

Status VideoTransport::commitMipiAtomicFrame(){
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return commitMipiPresentationLegacy();
#endif
#if NICE_GFX_P4_NATIVE_STAGE_PROVIDER
  if (nativeStagePending()) return failMipiAtomic(Status::IoError);
#endif
  if(mipiAtomicFailure_!=Status::Ok)return mipiAtomicFailure_;
  if(!mipiAtomicOpen_)return waitMipiAtomicFlip();
  Status s=wait();if(s!=Status::Ok)return failMipiAtomic(s);
  if(!panel_||!mipiFrameFence_||rgbFramebuffer_!=mipiFrames_[mipiFront_^1])
    return failMipiAtomic(Status::IoError);
  // Flush the complete inactive image, including mapped native painters, once.
  // Never issue draw_bitmap for individual tiles in the atomic path.
  const size_t bytes=rasterWidth()*rasterHeight()*sizeof(uint16_t);
  const int64_t validationStarted=copyStats_?esp_timer_get_time():0;
  const bool delegated=canDelegateMipiSdkFlush(bytes);
  if(copyStats_)copyStats_->sdkFlushValidationMicros+=uint64_t(esp_timer_get_time()-validationStarted);
  if(delegated){
    // Exact audited SDK own-FB full-frame draw below performs this same full
    // C2M synchronously BEFORE cur_fb_index can change. No inheritance/cache
    // fence is removed. All possible msync esp_err validations were checked.
  }else{
    const int64_t manualStarted=copyStats_?esp_timer_get_time():0;
    s=convert(esp_cache_msync(rgbFramebuffer_,bytes,
      ESP_CACHE_MSYNC_FLAG_DIR_C2M|ESP_CACHE_MSYNC_FLAG_UNALIGNED));
    if(copyStats_){++copyStats_->sdkFlushManualCalls;
      copyStats_->sdkFlushManualMicros+=uint64_t(esp_timer_get_time()-manualStarted);
#if NICE_GFX_P4_MIPI_DELEGATE_SDK_FLUSH
      ++copyStats_->sdkFlushValidationFallbacks;
#endif
    }
    if(s!=Status::Ok)return failMipiAtomic(s);
  }
  mipiAtomicOpen_=mipiAtomicExplicit_=mipiFrame_=mipiBatch_=false;
  mipiAtomicPending_=true;
  const int pinnedCore=xTaskGetCoreID(nullptr);
  const int interruptCore=mipiInterruptCore_.load(std::memory_order_acquire);
  const esp_err_t submitted=esp_lcd_panel_draw_bitmap(panel_,0,0,
    int(rasterWidth()),int(rasterHeight()),rgbFramebuffer_);
  if(submitted!=ESP_OK)return failMipiAtomic(convert(submitted));
  if(delegated&&copyStats_){++copyStats_->sdkFlushDelegatedCommits;copyStats_->sdkFlushDelegatedBytes+=bytes;}
  // On the same CPU a task cannot run between the SDK ISR's cur_fb_index
  // snapshot and its frame-complete callback: an old-index callback must have
  // completed before draw_bitmap can return. Therefore the NEXT callback
  // after this baseline necessarily restarts DMA on our newly submitted FB.
  // Require a genuinely pinned producer, not merely equal before/after CPU
  // samples (an unpinned task could migrate out and back during submission).
  // Unknown/other-core IRQs retain the conservative two-completion proof.
  mipiFenceCompletions_=2;
#if !defined(NICE_GFX_P4_MIPI_FORCE_TWO_FRAME_FENCE) || !NICE_GFX_P4_MIPI_FORCE_TWO_FRAME_FENCE
  if(pinnedCore>=0&&pinnedCore==xPortGetCoreID()&&pinnedCore==xTaskGetCoreID(nullptr)&&
     interruptCore==pinnedCore&&mipiInterruptCore_.load(std::memory_order_acquire)==interruptCore)
    mipiFenceCompletions_=1;
#else
  (void)pinnedCore;(void)interruptCore;
#endif
  mipiFenceBaseline_=mipiFrameSequence_.load(std::memory_order_acquire);
  mipiStaleFull_=mipiDamageFull_;mipiStaleCount_=mipiDamageCount_;
  for(size_t i=0;i<mipiStaleCount_;++i)mipiStaleDamage_[i]=mipiDamage_[i];
  if(copyStats_)++copyStats_->frameCommits;
  const Status flipped=waitMipiAtomicFlip();if(flipped!=Status::Ok)return flipped;
  return startMipiInheritancePrefetch();
}

Status VideoTransport::flushMipiDirty(){
  if(!mipiDirty_||mipiDirtyTop_>=mipiDirtyBottom_)return result_;
  const bool batch=mipiBatch_,frame=mipiFrame_;
  mipiBatch_=mipiFrame_=false;
  if(copyStats_)++copyStats_->cacheBatches;
  // Merge nearby linear ranges, including the gap between adjacent narrow
  // scanlines. One cache command is cheaper than a command for each glyph or
  // diagonal-line pixel; C2M safely preserves clean pixels in those gaps.
  size_t first=0,last=0;
  const auto sync=[&](){
    if(first==last)return Status::Ok;
    const int64_t at=copyStats_?esp_timer_get_time():0;
    const auto s=convert(esp_cache_msync(rgbFramebuffer_+first,(last-first)*2,
      ESP_CACHE_MSYNC_FLAG_DIR_C2M|ESP_CACHE_MSYNC_FLAG_UNALIGNED));
    if(copyStats_){++copyStats_->cacheSyncCalls;copyStats_->cacheSyncBytes+=(last-first)*2;copyStats_->framebufferSyncMicros+=uint64_t(esp_timer_get_time()-at);}
    return s;
  };
  for(size_t row=mipiDirtyTop_;row<mipiDirtyBottom_;++row){
    const auto span=mipiDirty_[row];if(span.left>=span.right)continue;
    const size_t begin=row*rasterWidth()+span.left,end=row*rasterWidth()+span.right;
    if(first!=last&&begin>last+512){
      const Status s=sync();if(s!=Status::Ok){mipiBatch_=batch;mipiFrame_=frame;return result_=s;}
      first=last=0;
    }
    if(first==last)first=begin;
    last=end;
  }
  const Status s=sync();if(s!=Status::Ok){mipiBatch_=batch;mipiFrame_=frame;return result_=s;}
  for(size_t row=mipiDirtyTop_;row<mipiDirtyBottom_;++row)mipiDirty_[row]={uint16_t(rasterWidth()),0};
  mipiDirtyTop_=rasterHeight();mipiDirtyBottom_=0;
  mipiBatch_=batch;mipiFrame_=frame;
  return result_=Status::Ok;
}
} // namespace nice_gfx
#endif
#endif
