#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#include "Esp32Video.h"
#if SOC_LCD_RGB_SUPPORTED || SOC_MIPI_DSI_SUPPORTED
#include "esp_timer.h"
#include "freertos/task.h"
#include <string.h>
#include <algorithm>
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32P4)
#include "esp_cache.h"
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "esp_private/esp_cache_private.h"
#include "esp_memory_utils.h"
#include "../Acceleration/Rgb565Dma2dCopy.h"
#endif

namespace nice_gfx {
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4)
bool VideoTransport::copyPreviousAtomicRgb(const DirtyRect &target,int32_t sourceX,int32_t sourceY) {
#if SOC_PPA_SUPPORTED
  const PixelView source=previousAtomicRgbPixels();
  if(!source.valid()||target.x<0||target.y<0||sourceX<0||sourceY<0||
     target.width<=0||target.height<=0||
     size_t(std::max(target.x,sourceX))+size_t(target.width)>source.width||
     size_t(std::max(target.y,sourceY))+size_t(target.height)>source.height)return false;
  const auto *origin=source.data+(size_t(sourceY)*source.stride+size_t(sourceX))*2;
  const PixelView crop(origin,size_t(target.width),size_t(target.height),source.stride,PixelOrder::Native);
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES && NICE_GFX_P4_MIPI_PARTIAL_BOUNDARY_GUARD
  // Keep the complete PPA blocks accelerated on a width that hits the
  // identity-SRM tail guard. The immutable previous lease cannot alias this
  // drawing lease. The final few pixels in each row are owner-task stores.
  if(mipiPresentationBound_&&crop.width>=64&&ppaRgb565IdentityHasUnsafeTail(crop.width,crop.height)){
    const size_t width=crop.width&~size_t(63);
    const PixelView aligned(origin,width,crop.height,crop.stride,PixelOrder::Native);
    if(!copyWithPpa(target.x,target.y,aligned))return false;
    const size_t tail=crop.width-width;
    auto *out=rgbFramebuffer_+size_t(target.y)*rasterWidth()+size_t(target.x)+width;
    const auto *in=origin+width*sizeof(uint16_t);
    for(size_t row=0;row<crop.height;++row){
      memcpy(out+row*rasterWidth(),in+row*crop.stride*sizeof(uint16_t),tail*sizeof(uint16_t));
    }
    if(copyStats_)copyStats_->cpuPixels+=tail*crop.height;
    return true;
  }
#endif
  return copyWithPpa(target.x,target.y,crop);
#else
  (void)target;(void)sourceX;(void)sourceY;
  return false;
#endif
}
#endif

#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
Status VideoTransport::copyPreviousAtomicRgbWhile(const DirtyRect &target,int32_t sourceX,int32_t sourceY,
                                                  AtomicCopyWork callback,void *context){
#if SOC_PPA_SUPPORTED
  const PixelView source=previousAtomicRgbPixels();
  if(!mipiPresentationBound_||!ppaCopy_||!callback||!source.valid()||target.x<0||target.y<0||
     sourceX<0||sourceY<0||target.width<=0||target.height<=0||
     size_t(std::max(target.x,sourceX))+size_t(target.width)>source.width||
     size_t(std::max(target.y,sourceY))+size_t(target.height)>source.height||
     !mipiDrawingCovers(target))return Status::Unsupported;
  if(!mipiCopyDone_){
    const auto done=xSemaphoreCreateBinary();
    if(!done)return Status::Unsupported;
    ppa_event_callbacks_t callbacks={};
    callbacks.on_trans_done=mipiPpaCopyDone;
    if(ppa_client_register_event_callbacks(ppaCopy_,&callbacks)!=ESP_OK){
      vSemaphoreDelete(done);
      return Status::Unsupported;
    }
    mipiCopyDone_=done;
  }
  const auto *origin=source.data+(size_t(sourceY)*source.stride+size_t(sourceX))*sizeof(uint16_t);
  const PixelView crop(origin,size_t(target.width),size_t(target.height),source.stride,PixelOrder::Native);
  PpaCopyWork work{callback,context};
  if(copyWithPpa(target.x,target.y,crop,false,&work)){
    if(copyStats_)++copyStats_->ppaOverlappedCopies;
    return work.status==Status::Unsupported?Status::IoError:work.status;
  }
  return work.started?Status::IoError:Status::Unsupported;
#else
  (void)target;(void)sourceX;(void)sourceY;(void)callback;(void)context;
  return Status::Unsupported;
#endif
}
#if SOC_PPA_SUPPORTED
bool IRAM_ATTR VideoTransport::mipiPpaCopyDone(ppa_client_handle_t,ppa_event_data_t *,void *context){
  return context?complete(context):false;
}
#endif
#endif

Status VideoTransport::drawBitmap(int x0, int y0, int x1, int y1, const uint16_t *pixels) {
  if (!panel_ || !rasterReady()) return Status::NotInitialized;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_)return drawPixelView(x0,y0,PixelView(pixels,size_t(x1-x0),size_t(y1-y0),size_t(x1-x0),PixelOrder::Native));
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  if(frameAtomic_)return drawPixelView(x0,y0,PixelView(pixels,size_t(x1-x0),size_t(y1-y0),size_t(x1-x0),PixelOrder::Native));
#endif
  const Status s = wait();
  if (s != Status::Ok) return s;
  while (xSemaphoreTake(completed_, 0) == pdTRUE) {}
  if (swapRedBlue_) {
    const size_t count = size_t(x1 - x0) * size_t(y1 - y0);
    for (size_t i = 0; i < count; ++i) {
      const uint16_t color = pixels[i];
      scratch_[i] = uint16_t((color & 0x07E0) | ((color & 0x001F) << 11) | (color >> 11));
    }
    pixels = scratch_;
  }
  pending_ = true;
#if SOC_LCD_RGB_SUPPORTED
  if(copyStats_)copyStats_->cpuPixels+=uint64_t(x1-x0)*(y1-y0);
#endif
  result_ = convert(esp_lcd_panel_draw_bitmap(panel_, x0, y0, x1, y1, pixels));
  if (result_ != Status::Ok) { pending_ = false; return result_; }
  return wait();
}

Status VideoTransport::copySurfaceRows(const NativeFramebuffer &frame,int32_t y,PixelView source){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_&&mipiAtomicFailure_!=Status::Ok)return mipiAtomicFailure_;
  if(interface_!=VideoInterface::MIPI||pending_||!mipiGdma_||!mipiGdmaDone_||xPortInIsrContext()||!xPortCanYield()||
     !source.valid()||source.order!=PixelOrder::Native||y<0||!frame.pixels||!frame.width||!frame.height||
     frame.stride!=frame.width||source.width!=frame.width||source.stride!=source.width||
     size_t(y)>frame.height||source.height>frame.height-size_t(y)||frame.height>SIZE_MAX/frame.stride/2||
     frame.bytes<frame.stride*frame.height*2||source.height>SIZE_MAX/source.width/2||source.width*source.height<2048)return Status::Unsupported;
  const uintptr_t target=reinterpret_cast<uintptr_t>(frame.pixels),display=reinterpret_cast<uintptr_t>(rgbFramebuffer_);
  const size_t bytes=frame.stride*frame.height*2,displayBytes=rasterWidth()*rasterHeight()*2;
  if(target>UINTPTR_MAX-bytes||(rgbFramebuffer_&&target<display+displayBytes&&display<target+bytes))return Status::Unsupported;
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiAtomic_)for(unsigned i=0;i<(mipiPresentationBound_?3u:2u);++i){
#else
  if(mipiAtomic_)for(unsigned i=0;i<2;++i){
#endif
    const uintptr_t sdk=reinterpret_cast<uintptr_t>(mipiFrames_[i]);
    if(sdk&&target<sdk+displayBytes&&sdk<target+bytes)return Status::Unsupported;
  }
  // The existing per-display AXI engine already owns cache synchronization,
  // first-transfer verification and a fence for every accepted source. This
  // independent target never enters the transport's dirty/present lifecycle.
  return copyContiguousGdma(frame.pixels+size_t(y)*frame.stride,source.data,source.width*source.height*2)?Status::Ok:Status::Unsupported;
#else
  (void)frame;(void)y;(void)source;return Status::Unsupported;
#endif
}

#if defined(CONFIG_IDF_TARGET_ESP32P4)
bool IRAM_ATTR VideoTransport::gdmaDone(async_memcpy_handle_t,async_memcpy_event_t*,void *context){
  return complete(context);
}
bool VideoTransport::copyWithGdma(int x,int y,PixelView view){
  if(mipiAtomic_&&(!mipiAtomicOpen_||mipiAtomicFailure_!=Status::Ok))return false;
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(mipiPresentationBound_&&!validMipiDrawing(mipiDrawingLease_))return false;
  if(!mipiPresentationBound_)
#endif
  if(mipiAtomicPending_)return false;
  if(!mipiGdma_||!mipiGdmaDone_||swapRedBlue_||view.order!=PixelOrder::Native||
     x!=0||view.width!=rasterWidth()||view.stride!=view.width||view.width*view.height<2048||
     (reinterpret_cast<uintptr_t>(view.data)&15)||
     (!esp_ptr_internal(view.data)&&!esp_ptr_external_ram(view.data)))return false;
  const size_t bytes=view.width*view.height*2;
  auto *out=rgbFramebuffer_+size_t(y)*rasterWidth();
  // DMA invalidation must stay inside the framebuffer allocation and cannot
  // discard neighboring dirty pixels. Only complete cache-aligned rows qualify.
  if(!ppaCacheLine_||reinterpret_cast<uintptr_t>(out)%ppaCacheLine_||bytes%ppaCacheLine_)return false;
  const uintptr_t source=reinterpret_cast<uintptr_t>(view.data),base=reinterpret_cast<uintptr_t>(rgbFramebuffer_);
  const size_t frameBytes=rasterWidth()*rasterHeight()*2;
  if(source<base+frameBytes&&base<source+bytes)return false;
  return copyContiguousGdma(out,view.data,bytes);
}
bool VideoTransport::copyContiguousGdma(uint16_t *out,const void *input,size_t bytes){
  if(!mipiGdma_||!mipiGdmaDone_||!out||!input||!bytes||!ppaCacheLine_||
     reinterpret_cast<uintptr_t>(out)%ppaCacheLine_||bytes%ppaCacheLine_||(reinterpret_cast<uintptr_t>(input)&15))return false;
  const uintptr_t source=reinterpret_cast<uintptr_t>(input),target=reinterpret_cast<uintptr_t>(out);
  if(source>UINTPTR_MAX-bytes||target>UINTPTR_MAX-bytes||(source<target+bytes&&target<source+bytes))return false;
  const auto ram=[](uintptr_t address,size_t count){return (esp_ptr_internal(reinterpret_cast<void*>(address))&&esp_ptr_internal(reinterpret_cast<void*>(address+count-1)))||
    (esp_ptr_external_ram(reinterpret_cast<void*>(address))&&esp_ptr_external_ram(reinterpret_cast<void*>(address+count-1)));};
  if(!ram(source,bytes)||!ram(target,bytes))return false;
  while(xSemaphoreTake(mipiGdmaDone_,0)==pdTRUE){}
  const auto accepted=esp_async_memcpy(mipiGdma_,out,const_cast<void*>(input),bytes,gdmaDone,mipiGdmaDone_);
  if(accepted!=ESP_OK){if(copyStats_)++copyStats_->gdmaFailures;return false;}
  // Always fence an accepted source before returning or taking a CPU fallback.
  xSemaphoreTake(mipiGdmaDone_,portMAX_DELAY);
  if(esp_cache_msync(out,bytes,ESP_CACHE_MSYNC_FLAG_DIR_M2C)!=ESP_OK){if(copyStats_)++copyStats_->gdmaFailures;return false;}
  if(!mipiGdmaVerified_){
    if(memcmp(out,input,bytes)){
      if(copyStats_){++copyStats_->gdmaVerificationFailures;copyStats_->gdmaReady=false;}
      if(esp_async_memcpy_uninstall(mipiGdma_)==ESP_OK)mipiGdma_=nullptr;
      return false;
    }
    mipiGdmaVerified_=true;
  }
  if(copyStats_){++copyStats_->gdmaTransfers;copyStats_->gdmaPixels+=bytes/2;}
  return true;
}

#if NICE_GFX_P4_MIPI_PARTIAL_BOUNDARY_GUARD
bool VideoTransport::ppaRgb565IdentityHasUnsafeTail(size_t width,size_t height){
  if(!width||!height)return false;
  const size_t tailWidth=width&63u;
  const size_t tailHeight16=((height-1u)&15u)+1u;
  const size_t tailHeight32=((height-1u)&31u)+1u;
  return tailWidth*tailHeight16==96u||tailWidth*tailHeight32==96u;
}
#endif
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32P4)
Status VideoTransport::synchronizeFramebuffer(int x, int y, size_t width, size_t height, bool cpuWritten) {
#if defined(CONFIG_IDF_TARGET_ESP32S3)
  if (!cpuWritten || frameAtomic_) return result_ = Status::Ok;
  // Let the installed SDK preserve its bounce-buffer/cache coherency policy.
  // Passing its own framebuffer bypasses its CPU pixel copy. This remains a
  // source-completion fence, never a VSYNC wait or a framebuffer flip.
  while (xSemaphoreTake(completed_, 0) == pdTRUE) {}
  pending_ = true;
  result_ = convert(esp_lcd_panel_draw_bitmap(panel_, x, y, x+int(width), y+int(height), rgbFramebuffer_));
  if (result_ != Status::Ok) { pending_ = false; return result_; }
  return wait();
#else
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  // Preserve RGB's SDK submission/callback behavior on P4. The mapped MIPI
  // surface is already the sole scanout buffer and needs only dirty writeback.
  if(interface_ != VideoInterface::MIPI){
    while(xSemaphoreTake(completed_,0)==pdTRUE){}
    pending_=true;
    result_=convert(esp_lcd_panel_draw_bitmap(panel_,x,y,x+int(width),y+int(height),rgbFramebuffer_));
    if(result_!=Status::Ok){pending_=false;return result_;}
    return wait();
  }
#endif
  // CPU stores and blocking PPA have consumed their sources. Cache maintenance
  // does not publish an atomic back buffer: only commitFrame changes DMA links.
  if (!cpuWritten) return result_ = Status::Ok;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  // Both atomic presentation paths write back the entire inactive framebuffer
  // before handing it to scanout. Only single-buffer batches need row spans.
  if (deferAtomicWriteback_ && mipiFrame_) {
    if (copyStats_) ++copyStats_->cacheCoalescedWrites;
    return result_ = Status::Ok;
  }
  if(mipiDirty_&&(mipiBatch_||mipiFrame_)){
    const size_t top=size_t(y),bottom=top+height;
    for(size_t row=top;row<bottom;++row){
      auto &span=mipiDirty_[row];
      if(size_t(x)<span.left)span.left=uint16_t(x);
      if(size_t(x)+width>span.right)span.right=uint16_t(size_t(x)+width);
    }
    if(top<mipiDirtyTop_)mipiDirtyTop_=top;
    if(bottom>mipiDirtyBottom_)mipiDirtyBottom_=bottom;
    if(copyStats_)++copyStats_->cacheCoalescedWrites;
    return result_=Status::Ok;
  }
#endif
#if !defined(CONFIG_IDF_TARGET_ESP32P4)
  if (!esp_cache_get_line_size_by_addr(rgbFramebuffer_)) return result_ = Status::Ok;
#endif
  struct SyncTimer {
    VideoCopyStats *stats; int64_t started;
    ~SyncTimer(){if(stats)stats->framebufferSyncMicros+=uint64_t(esp_timer_get_time()-started);}
  } syncTimer{copyStats_,copyStats_?esp_timer_get_time():0};
  auto *first = rgbFramebuffer_ + size_t(y) * rasterWidth() + size_t(x);
  const int flags = ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED;
  const auto sync=[&](void *address,size_t bytes){
    if(copyStats_){++copyStats_->cacheSyncCalls;copyStats_->cacheSyncBytes+=bytes;}
    return convert(esp_cache_msync(address,bytes,flags));
  };
  // A narrow tile must not write back every LCD scanline it intersects.
  // C2M preserves neighboring pixels sharing either boundary cache line.
  if (height == 1 || width * 2 >= rasterWidth())
    return result_ = sync(first, ((height - 1) * rasterWidth() + width) * 2);
  for (size_t row = 0; row < height; ++row) {
    const Status s = sync(first + row * rasterWidth(), width * 2);
    if (s != Status::Ok) return result_ = s;
  }
  return result_ = Status::Ok;
#endif
}

Status VideoTransport::drawFillRect(int x, int y, size_t width, size_t height, uint16_t color) {
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_&&mipiTypedDrawing_)return failMipiAtomic(Status::IoError);
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(!mipiPresentationBound_)
#endif
  if(mipiAtomic_)retainedTags_.written(mipiFront_^1,{x,y,int32_t(width),int32_t(height)});
#endif
  if (!rgbFramebuffer_) return Status::NotInitialized;
  const Status s = wait();
  if (s != Status::Ok) return s;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_){const Status acquired=beginMipiAtomicFrame(false);if(acquired!=Status::Ok)return acquired;
    noteMipiDamage(x,y,width,height);}
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_&&(!validMipiDrawing(mipiDrawingLease_)||width>INT32_MAX||height>INT32_MAX||
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
    !recordMipiLegacyDamage({x,y,int32_t(width),int32_t(height)})))return failMipiAtomic(Status::IoError);
#else
    !mipiDrawingCovers({x,y,int32_t(width),int32_t(height)})))return failMipiAtomic(Status::IoError);
#endif
#endif
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  const DirtyRect overwrite(x, y, int32_t(width), int32_t(height));
  const Status acquired=ensureAtomicFrame(&overwrite);if(acquired!=Status::Ok)return acquired;
#endif
  if (swapRedBlue_) color = uint16_t((color & 0x07E0) | ((color & 0x001F) << 11) | (color >> 11));
#if SOC_PPA_SUPPORTED && (defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4))
  if (width*height>=4096 && fillWithPpa(x, y, width, height, color)) return result_ = Status::Ok;
#endif
  const auto fillSpan = [color](uint16_t *out, size_t count) {
#if defined(__GNUC__)
    // An aligned word store writes two PSRAM pixels. Avoid both staging and
    // the peripheral driver's halfword copy for every individual scanline.
    typedef uint32_t FillWord __attribute__((__may_alias__));
    if ((reinterpret_cast<uintptr_t>(out) & 3) && count) { *out++ = color; --count; }
    auto *words = reinterpret_cast<FillWord *>(out);
    const uint32_t pair = uint32_t(color) | (uint32_t(color) << 16);
    while (count >= 8) {
      words[0] = pair; words[1] = pair; words[2] = pair; words[3] = pair;
      words += 4; count -= 8;
    }
    while (count >= 2) { *words++ = pair; count -= 2; }
    out = reinterpret_cast<uint16_t *>(words);
#endif
    while (count--) *out++ = color;
  };
  uint16_t *out = rgbFramebuffer_ + size_t(y) * rasterWidth() + size_t(x);
  if (width == rasterWidth()) fillSpan(out, width * height);
  else for (size_t row = 0; row < height; ++row) fillSpan(out + row * rasterWidth(), width);
#if SOC_LCD_RGB_SUPPORTED
  if (copyStats_) copyStats_->cpuPixels += uint64_t(width) * height;
#endif
  return synchronizeFramebuffer(x, y, width, height, true);
}
#endif

Status VideoTransport::drawPixelView(int x, int y, PixelView view) {
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_&&mipiTypedDrawing_){
    const DirtyRect area(x,y,int32_t(view.width),int32_t(view.height));
    if(!validMipiDrawing(mipiDrawingLease_)||!view.valid()||view.width>INT32_MAX||view.height>INT32_MAX||
      !mipiDrawingCovers(area)||view.order!=PixelOrder::Native||view.stride!=rasterWidth()||
      view.data!=reinterpret_cast<const uint8_t*>(rgbFramebuffer_+size_t(y)*rasterWidth()+size_t(x)))
      return failMipiAtomic(Status::IoError);
    const Status copied=copyOnlyMipiWait();return copied==Status::Ok?synchronizeFramebuffer(x,y,view.width,view.height,true):copied;
  }
#endif
  if (!rgbFramebuffer_) return Status::NotInitialized;
  const Status s = wait();
  if (s != Status::Ok) return s;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_){const Status acquired=beginMipiAtomicFrame(false);if(acquired!=Status::Ok)return acquired;
    noteMipiDamage(x,y,view.width,view.height);}
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_&&(!validMipiDrawing(mipiDrawingLease_)||view.width>INT32_MAX||view.height>INT32_MAX||
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
    !recordMipiLegacyDamage({x,y,int32_t(view.width),int32_t(view.height)})))return failMipiAtomic(Status::IoError);
#else
    !mipiDrawingCovers({x,y,int32_t(view.width),int32_t(view.height)})))return failMipiAtomic(Status::IoError);
#endif
#endif
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3)
  const DirtyRect overwrite(x, y, int32_t(view.width), int32_t(view.height));
  const Status acquired=ensureAtomicFrame(&overwrite);if(acquired!=Status::Ok)return acquired;
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32P4)
  // A producer can render directly into the mapped native scanout buffer.
  // Submitting that exact rectangle commits its cache lines, without another
  // SRM transaction or overlapping memcpy. Keep the ordinary present() path.
  if (!swapRedBlue_ && view.order == PixelOrder::Native && view.stride == rasterWidth() &&
      view.data == reinterpret_cast<const uint8_t *>(rgbFramebuffer_ + size_t(y) * rasterWidth() + size_t(x))) {
#if SOC_LCD_RGB_SUPPORTED
    if (copyStats_) { ++copyStats_->mappedTransfers; copyStats_->mappedPixels += uint64_t(view.width) * view.height; }
#endif
    return synchronizeFramebuffer(x, y, view.width, view.height, true);
  }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(!mipiPresentationBound_)
#endif
  if(mipiAtomic_)retainedTags_.written(mipiFront_^1,{x,y,int32_t(view.width),int32_t(view.height)});
#endif
  bool copied=false;
  bool dmaCopied=false;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  copied=dmaCopied=copyWithGdma(x,y,view);
#if NICE_GFX_DETAIL_RGB565_DMA2D && NICE_GFX_P4_DMA2D_COPY
  // A cropped PixelView need only own (height-1)*stride+width pixels. Only
  // packed input proves the complete allocation used by driver cache sync.
  // Narrow/tiny ROIs cost more to fence than to draw through the usual path.
  const size_t screenWidth=rasterWidth();
  if(!copied && mipiCopyDma2d_ && !swapRedBlue_ && view.order==PixelOrder::Native &&
     view.stride==view.width && view.width>=128 && view.width<screenWidth &&
     view.width*4>=screenWidth && view.width*view.height>=8192 &&
     !(x&1) && ppaCacheLine_ && !(reinterpret_cast<uintptr_t>(view.data)%ppaCacheLine_) &&
     !((view.width*2)%ppaCacheLine_) &&
     esp_ptr_external_ram(view.data)){
    const size_t screenHeight=rasterHeight();
    const NativeFramebuffer target{rgbFramebuffer_,screenWidth,screenHeight,screenWidth,screenWidth*screenHeight*2};
    // An upload's calling task owns its descriptors through actual EOF and
    // cache invalidation. No task-owned DMA state survives a display blit.
    platform::rgb565_dma2d::Context transfer(true);
    const Status status=transfer.copyIntoNative(target,x,y,view,view.width*view.height*2,0,0,view.width,view.height);
    const Status released=transfer.end();
    if(released!=Status::Ok || (status!=Status::Ok && status!=Status::Unsupported)){
      mipiCopyDma2d_=false;
      if(copyStats_)++copyStats_->dma2dCopyFailures;
      return result_=released!=Status::Ok?released:status;
    }
    if(status==Status::Ok){
      if(copyStats_){++copyStats_->dma2dCopyTransfers;copyStats_->dma2dCopyPixels+=view.width*view.height;}
      copied=dmaCopied=true;
    }
  }
#endif
#endif
#if SOC_PPA_SUPPORTED && (defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4))
  if(!copied)copied=dmaCopied=copyWithPpa(x,y,view);
#endif
#if SOC_LCD_RGB_SUPPORTED
  if(!copied&&copyStats_)copyStats_->cpuPixels+=uint64_t(view.width)*view.height;
#endif
  if(!copied && interface_==VideoInterface::MIPI && view.order==PixelOrder::Native &&
     !swapRedBlue_ && x==0 && view.width==rasterWidth() && view.stride==view.width){
    memcpy(rgbFramebuffer_+size_t(y)*rasterWidth(),view.data,view.width*view.height*2);
    copied=true;
  }
  if(!copied)for (size_t row = 0; row < view.height; ++row) {
    uint16_t *out = rgbFramebuffer_ + (size_t(y) + row) * rasterWidth() + size_t(x);
    const uint8_t *in = view.data + row * view.stride * 2;
    if (view.order == PixelOrder::Native && !swapRedBlue_) memcpy(out, in, view.width * 2);
    else {
      size_t i=0;
#if defined(__GNUC__) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
      // PSRAM halfword stores are expensive on S31. Stream aligned words,
      // converting two wire pixels per store without a second staging copy.
      typedef uint32_t CopyWord __attribute__((__may_alias__));
      if (!(reinterpret_cast<uintptr_t>(out)&3) && !(reinterpret_cast<uintptr_t>(in)&3)) {
        auto *dst=reinterpret_cast<CopyWord *>(out);
        const auto *src=reinterpret_cast<const CopyWord *>(in);
        const auto convertPair=[&](uint32_t p){
          if(view.order==PixelOrder::Wire)p=((p&0x00FF00FFu)<<8)|((p>>8)&0x00FF00FFu);
          if(swapRedBlue_)p=(p&0x07E007E0u)|((p&0x001F001Fu)<<11)|((p>>11)&0x001F001Fu);
          return p;
        };
        for(;i+7<view.width;i+=8,src+=4,dst+=4){
          const uint32_t a=src[0],b=src[1],c=src[2],d=src[3];
          dst[0]=convertPair(a);dst[1]=convertPair(b);dst[2]=convertPair(c);dst[3]=convertPair(d);
        }
        for(;i+1<view.width;i+=2)*dst++=convertPair(*src++);
      }
#endif
      for (; i < view.width; ++i) {
      uint16_t c;
      if (view.order == PixelOrder::Wire) c = uint16_t(uint16_t(in[2*i]) << 8 | in[2*i+1]);
      else { const uint8_t *p=in+2*i; c=uint16_t(p[0] | uint16_t(p[1]) << 8); }
      if (swapRedBlue_) c=uint16_t((c & 0x07E0) | ((c & 0x001F) << 11) | (c >> 11));
      out[i]=c;
      }
    }
  }
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32P4)
  // Blocking PPA already synchronized its output; CPU writes need only the
  // dirty pixels written back, rather than every complete LCD scanline.
  return synchronizeFramebuffer(x, y, view.width, view.height,
    !dmaCopied);
#else
  // The IDF recognizes its own framebuffer and skips its pixel-by-pixel copy.
  // This still performs the required cache writeback without bounce buffers,
  // and preserves source-completion/on-demand semantics on IDF 5 and IDF 6.
  while (xSemaphoreTake(completed_, 0) == pdTRUE) {}
  pending_=true;
  result_=convert(esp_lcd_panel_draw_bitmap(panel_, x, y, x+int(view.width), y+int(view.height), rgbFramebuffer_));
  if (result_ != Status::Ok) { pending_=false; return result_; }
  return wait();
#endif
}

#if SOC_PPA_SUPPORTED && (defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4))
bool VideoTransport::fillWithPpa(int x,int y,size_t width,size_t height,uint16_t color){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_&&(!mipiAtomicOpen_||mipiAtomicFailure_!=Status::Ok))return false;
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(mipiPresentationBound_&&!validMipiDrawing(mipiDrawingLease_))return false;
  if(!mipiPresentationBound_)
#endif
  if(mipiAtomicPending_)return false;
#endif
  // Keep tiny rectangles on the CPU to avoid DMA submission/wakeup overhead.
  // Card-size erases (for example 232x132) are frequent during cached layer
  // motion. At least 8 KiB of output uses the blocking DMA path.
  // The hardware descriptor and fill block dimensions are 14-bit on S31.
  if(!ppaFill_||ppaFillRejected_||width*height<4096||rasterWidth()>0x3FFF||rasterHeight()>0x3FFF)return false;
  const size_t bytes=rasterWidth()*rasterHeight()*2;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  const size_t line=ppaCacheLine_;
#else
  const size_t line=esp_cache_get_line_size_by_addr(rgbFramebuffer_);
#endif
  if(!line||bytes%line||reinterpret_cast<uintptr_t>(rgbFramebuffer_)%line)return false;
  const size_t begin=(size_t(y)*rasterWidth()*2)&~(line-1);
  const size_t end=((size_t(y)+height)*rasterWidth()*2+line-1)&~(line-1);
  if(end>bytes)return false;
  auto *region=reinterpret_cast<uint8_t*>(rgbFramebuffer_)+begin;
  ppa_fill_oper_config_t operation={};
  operation.out.buffer=rgbFramebuffer_;operation.out.buffer_size=bytes;
  operation.out.pic_w=rasterWidth();operation.out.pic_h=rasterHeight();
  operation.out.block_offset_x=x;operation.out.block_offset_y=y;
  operation.out.fill_cm=PPA_FILL_COLOR_MODE_RGB565;
  operation.fill_block_w=width;operation.fill_block_h=height;
  // The fill register takes ARGB8888 channels, including for RGB565 output.
  // Truncation by the hardware recovers every original 5/6/5 component exactly.
  operation.fill_argb_color.a=255;
  operation.fill_argb_color.r=uint8_t((color>>11)<<3);
  operation.fill_argb_color.g=uint8_t(((color>>5)&63)<<2);
  operation.fill_argb_color.b=uint8_t((color&31)<<3);
  operation.mode=PPA_TRANS_MODE_BLOCKING;
  // Unlike SRM, the SDK fill path writes back and invalidates the complete
  // output rows before DMA, preserving dirty neighbors outside the rectangle.
  if(ppa_do_fill(ppaFill_,&operation)!=ESP_OK){if(copyStats_)++copyStats_->ppaFillFailures;return false;}
  // Scanout/bounce readers may have re-cached those rows while DMA was writing.
  if(esp_cache_msync(region,end-begin,ESP_CACHE_MSYNC_FLAG_DIR_M2C)!=ESP_OK){if(copyStats_)++copyStats_->ppaFillFailures;return false;}
  const bool partial=x!=0||width!=rasterWidth();
  if(!ppaFillVerified_||(partial&&!ppaFillPartialVerified_)){
    bool exact=true;
    for(size_t row=0;row<height&&exact;++row)for(size_t col=0;col<width;++col)
      if(rgbFramebuffer_[(size_t(y)+row)*rasterWidth()+size_t(x)+col]!=color){exact=false;break;}
    if(!exact){
      ppaFillRejected_=true;
      if(copyStats_){++copyStats_->ppaFillVerificationFailures;copyStats_->ppaFillReady=false;}
      if(ppa_unregister_client(ppaFill_)==ESP_OK)ppaFill_=nullptr;
      return false;
    }
    ppaFillVerified_=true;if(partial)ppaFillPartialVerified_=true;
  }
  if(copyStats_){++copyStats_->ppaFillTransfers;copyStats_->ppaFillPixels+=uint64_t(width)*height;}
  return true;
}

bool VideoTransport::copyWithPpa(int x,int y,PixelView view,bool inheritingMipiFrame,PpaCopyWork *work){
#if !NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(work)return false;
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(mipiAtomic_){
    if(mipiAtomicFailure_!=Status::Ok||xPortInIsrContext()||!xPortCanYield())return false;
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
    if(mipiPresentationBound_){
      if(!validMipiDrawing(mipiDrawingLease_))return false;
    }else
#endif
    if(mipiAtomicOpen_==inheritingMipiFrame||mipiAtomicPending_)return false;
#if defined(CONFIG_SECURE_FLASH_ENC_ENABLED) && CONFIG_SECURE_FLASH_ENC_ENABLED
    return false;
#endif
#if NICE_GFX_P4_MIPI_PARTIAL_BOUNDARY_GUARD
    if(ppaRgb565IdentityHasUnsafeTail(view.width,view.height)){
      if(copyStats_&&inheritingMipiFrame)++copyStats_->partialInheritPpaBoundaryRejects;
      return false;
    }
#endif
  }
#else
  (void)inheritingMipiFrame;
#endif
  // S31 applies RGB swap before byte swap. With wire RGB565 input the two
  // operations do not commute; keep this combination on the exact CPU path.
  if(swapRedBlue_&&view.order==PixelOrder::Wire)return false;
  if(!ppaCopy_||view.width*view.height<256||view.stride>0x3FFF||view.height>0x3FFF)return false;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  // P4's setup cost exceeds CPU memcpy for small native rectangles. Byte
  // swapping benefits earlier. These cutoffs are measured on the JC4880.
  if(view.width*view.height<(view.order==PixelOrder::Wire?1024u:8192u))return false;
#endif
  const size_t bytes=rasterWidth()*rasterHeight()*2;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  const size_t line=ppaCacheLine_;
#else
  const size_t line=esp_cache_get_line_size_by_addr(rgbFramebuffer_);
#endif
  if(!line||bytes%line||reinterpret_cast<uintptr_t>(rgbFramebuffer_)%line)return false;
  const size_t begin=(size_t(y)*rasterWidth()*2)&~(line-1);
  const size_t end=((size_t(y)+view.height)*rasterWidth()*2+line-1)&~(line-1);
  if(end>bytes)return false;
  auto *region=reinterpret_cast<uint8_t*>(rgbFramebuffer_)+begin;
  // SRM's SDK implementation invalidates complete destination rows before
  // DMA. Preserve dirty neighbors for partial/cache-line-sharing writes. A
  // complete aligned row is overwritten, so its previous contents need no
  // redundant writeback (the common full-frame and full-width tile paths).
  const bool replacesCacheLines=x==0&&view.width==rasterWidth()&&
    (size_t(y)*rasterWidth()*2)%line==0&&(view.height*rasterWidth()*2)%line==0;
  if(!replacesCacheLines){
    const int64_t at=copyStats_?esp_timer_get_time():0;
    const auto sync=esp_cache_msync(region,end-begin,ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    if(copyStats_)copyStats_->ppaCopySyncMicros+=uint64_t(esp_timer_get_time()-at);
    if(sync!=ESP_OK)return false;
  }
  ppa_srm_oper_config_t operation={};
  operation.in.buffer=view.data;operation.in.pic_w=view.stride;operation.in.pic_h=view.height;
  operation.in.block_w=view.width;operation.in.block_h=view.height;operation.in.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
#if defined(CONFIG_IDF_TARGET_ESP32S31) || defined(CONFIG_IDF_TARGET_ESP32P4)
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  const bool atomic=mipiAtomic_;
#else
  const bool atomic=frameAtomic_;
#endif
  if(atomic&&view.order==PixelOrder::Native&&view.stride==rasterWidth()){
    const uintptr_t source=reinterpret_cast<uintptr_t>(view.data);
    uint8_t buffers=2;
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
    if(mipiPresentationBound_)buffers=3;
#endif
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
    if(framePipelined_)buffers=3;
#endif
    for(uint8_t i=0;i<buffers;++i){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
      const uint16_t *base=mipiFrames_[i];
#else
      const uint16_t *base=rgbFrames_[i<2?i:0];
#endif
#if NICE_GFX_S31_PIPELINED_FRAMEBUFFERS_AVAILABLE
      if(i==2)base=pipelineThird_;
#endif
      const uintptr_t begin=reinterpret_cast<uintptr_t>(base);
      if(source<begin||source-begin>=bytes||(source&1))continue;
      const size_t offset=(source-begin)/2,sx=offset%rasterWidth(),sy=offset/rasterWidth();
      if(view.width<=rasterWidth()-sx&&view.height<=rasterHeight()-sy){
        // Give the SDK the complete allocation, not an interior pointer whose
        // declared pic_w*pic_h could run past the final cropped scanline.
        operation.in.buffer=base;operation.in.pic_w=rasterWidth();operation.in.pic_h=rasterHeight();
        operation.in.block_offset_x=sx;operation.in.block_offset_y=sy;
      }
      break;
    }
  }
#endif
  operation.out.buffer=rgbFramebuffer_;operation.out.buffer_size=bytes;
  operation.out.pic_w=rasterWidth();operation.out.pic_h=rasterHeight();
  operation.out.block_offset_x=x;operation.out.block_offset_y=y;operation.out.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
  operation.scale_x=operation.scale_y=1.0f;operation.byte_swap=view.order==PixelOrder::Wire;
  operation.rgb_swap=swapRedBlue_;operation.mode=PPA_TRANS_MODE_BLOCKING;
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(work){
    if(!mipiCopyDone_)return false;
    while(xSemaphoreTake(mipiCopyDone_,0)==pdTRUE){}
    operation.mode=PPA_TRANS_MODE_NON_BLOCKING;
    operation.user_data=mipiCopyDone_;
  }
#endif
  const int64_t copyAt=copyStats_?esp_timer_get_time():0;
  const auto copied=ppa_do_scale_rotate_mirror(ppaCopy_,&operation);
  if(copyStats_)copyStats_->ppaCopyDriverMicros+=uint64_t(esp_timer_get_time()-copyAt);
  if(copied!=ESP_OK){if(copyStats_)++copyStats_->ppaFailures;return false;}
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(work){
    work->started=true;
    // The callback touches scratch only. The source and native back buffer
    // stay owned until DMA signals completion, including on a paint error.
    struct CopyFence {
      SemaphoreHandle_t done;
      ~CopyFence(){while(xSemaphoreTake(done,portMAX_DELAY)!=pdTRUE){}}
    } fence{mipiCopyDone_};
    work->status=work->callback(work->context);
  }
#endif
  // A bounce ISR could have cached these rows while DMA was writing them.
  const int64_t syncAt=copyStats_?esp_timer_get_time():0;
  const auto synced=esp_cache_msync(region,end-begin,ESP_CACHE_MSYNC_FLAG_DIR_M2C);
  if(copyStats_)copyStats_->ppaCopySyncMicros+=uint64_t(esp_timer_get_time()-syncAt);
  if(synced!=ESP_OK)return false;
  const bool partial=x!=0||view.width!=rasterWidth();
  if(!ppaVerified_||(partial&&!ppaPartialVerified_)){
    bool exact=true;
    for(size_t row=0;row<view.height&&exact;++row)for(size_t col=0;col<view.width;++col){
      const uint8_t *p=view.data+(row*view.stride+col)*2;
      uint16_t expected=view.order==PixelOrder::Wire?uint16_t(uint16_t(p[0])<<8|p[1]):uint16_t(p[0]|uint16_t(p[1])<<8);
      if(swapRedBlue_)expected=uint16_t((expected&0x07E0)|((expected&31)<<11)|(expected>>11));
      if(rgbFramebuffer_[(size_t(y)+row)*rasterWidth()+size_t(x)+col]!=expected){exact=false;break;}
    }
    if(!exact){
      if(copyStats_){++copyStats_->ppaVerificationFailures;copyStats_->ppaReady=false;}
      if(ppa_unregister_client(ppaCopy_)==ESP_OK)ppaCopy_=nullptr;
      return false;
    }
    ppaVerified_=true;if(partial)ppaPartialVerified_=true;
  }
  if(copyStats_){++copyStats_->ppaTransfers;copyStats_->ppaPixels+=uint64_t(view.width)*view.height;}
  return true;
}
#endif
} // namespace nice_gfx
#endif
#endif
