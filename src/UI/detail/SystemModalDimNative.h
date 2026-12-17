#pragma once
#include "BehaviorBackdrop.h"
#include "NativeWireCopy.h"

#ifndef NICE_GFX_UI_SYSTEM_MODAL_FUSED_DIM
#if defined(CONFIG_IDF_TARGET_ESP32S31) || \
    (defined(CONFIG_IDF_TARGET_ESP32P4) && defined(NICE_GFX_UI_SYSTEM_MODAL_DIRECT_PHYSICAL) && \
     NICE_GFX_UI_SYSTEM_MODAL_DIRECT_PHYSICAL)
#define NICE_GFX_UI_SYSTEM_MODAL_FUSED_DIM 1
#else
#define NICE_GFX_UI_SYSTEM_MODAL_FUSED_DIM 0
#endif
#endif

// Wire UI surfaces measured faster with the lookup kernel on S31.
// Keep exact word arithmetic available as an explicit platform override.
#ifndef NICE_GFX_UI_SYSTEM_MODAL_DIM_WORD_ARITHMETIC
#define NICE_GFX_UI_SYSTEM_MODAL_DIM_WORD_ARITHMETIC 0
#endif

#ifndef NICE_GFX_UI_SYSTEM_MODAL_DIM_PARALLEL
#if defined(CONFIG_IDF_TARGET_ESP32P4) && defined(NICE_GFX_UI_SYSTEM_MODAL_DIRECT_PHYSICAL) && NICE_GFX_UI_SYSTEM_MODAL_DIRECT_PHYSICAL
#define NICE_GFX_UI_SYSTEM_MODAL_DIM_PARALLEL 1
#else
#define NICE_GFX_UI_SYSTEM_MODAL_DIM_PARALLEL 0
#endif
#endif
#if NICE_GFX_UI_SYSTEM_MODAL_DIM_PARALLEL
#include "../../Platform/ESP32/Workers/SystemModalRowWorker.h"
#if NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
#include <esp_cache.h>
#include <esp_memory_utils.h>
#endif
#endif

namespace nice_gfx { namespace htmlui { namespace detail {

// Two independent 16-bit lanes per channel; the maximum numerator is 63*255.
// No rounding bias is added: this is the legacy floor(channel*keep/255).
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
inline uint32_t dimSystemModalPair(uint32_t value,uint32_t keep){
  const uint32_t red=rgb565_blend::divide255Pair(((value>>11)&0x001f001fu)*keep);
  const uint32_t green=rgb565_blend::divide255Pair(((value>>5)&0x003f003fu)*keep);
  const uint32_t blue=rgb565_blend::divide255Pair((value&0x001f001fu)*keep);
  return (red<<11)|(green<<5)|blue;
}

inline bool validSystemModalDimRows(const uint16_t *destination,size_t destinationCapacity,size_t destinationStride,
                                    const uint16_t *source,size_t sourceCapacity,size_t sourceStride,
                                    size_t width,size_t height,PixelOrder sourceOrder) {
  size_t outputWords,inputWords;
  if((sourceOrder!=PixelOrder::Native&&sourceOrder!=PixelOrder::Wire)||
     !nativeWireCopyFootprint(destination,destinationCapacity,destinationStride,width,height,outputWords)||
     !nativeWireCopyFootprint(source,sourceCapacity,sourceStride,width,height,inputWords))return false;
  const uintptr_t output=reinterpret_cast<uintptr_t>(destination),input=reinterpret_cast<uintptr_t>(source);
  return !(output<input+inputWords*2&&input<output+outputWords*2);
}

// Both owners of a split borrow the same immutable floor-rounding table.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((noinline,optimize("O3")))
#endif
inline void drawDimSystemModalRows(uint16_t *destination,size_t destinationStride,
                                   const uint16_t *source,size_t sourceStride,size_t width,size_t height,
                                   PixelOrder sourceOrder,const BackdropFloorLut &lut,uint32_t keep){
  (void)keep;
  for(size_t y=0;y<height;++y){
    auto *to=destination+y*destinationStride;const auto *from=source+y*sourceStride;size_t remaining=width;
    uint32_t previous=0,previousResult=0;bool cached=false;
#if defined(__GNUC__) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    if(!((reinterpret_cast<uintptr_t>(to)^reinterpret_cast<uintptr_t>(from))&3u)){
      if((reinterpret_cast<uintptr_t>(to)&3u)&&remaining){const uint16_t value=*from++;*to++=lut.color(sourceOrder==PixelOrder::Wire?rgb565_blend::fromWire(value):value);--remaining;}
      typedef uint32_t AliasWord __attribute__((__may_alias__));
      auto *out=reinterpret_cast<AliasWord*>(to);const auto *in=reinterpret_cast<const AliasWord*>(from);
      size_t pairs=remaining/2;
      while(pairs--){
        const uint32_t sample=*in++;
        if(!cached||sample!=previous){
#if NICE_GFX_UI_SYSTEM_MODAL_DIM_WORD_ARITHMETIC
          previousResult=dimSystemModalPair(sourceOrder==PixelOrder::Wire?rgb565_blend::swapPairBytes(sample):sample,keep);
#else
          const uint16_t first=uint16_t(sample),second=uint16_t(sample>>16);
          const uint16_t a=lut.color(sourceOrder==PixelOrder::Wire?rgb565_blend::fromWire(first):first);
          const uint16_t b=first==second?a:lut.color(sourceOrder==PixelOrder::Wire?rgb565_blend::fromWire(second):second);
          previousResult=uint32_t(a)|(uint32_t(b)<<16);
#endif
          previous=sample;cached=true;
        }
        *out++=previousResult;
      }
      to=reinterpret_cast<uint16_t*>(out);from=reinterpret_cast<const uint16_t*>(in);remaining&=1u;
    }
#endif
    while(remaining--){const uint16_t value=*from++;*to++=lut.color(sourceOrder==PixelOrder::Wire?rgb565_blend::fromWire(value):value);}
  }
}

// Validate both complete footprints before writing any pixel.
inline bool copyDimSystemModalRows(uint16_t *destination,size_t destinationCapacity,size_t destinationStride,
                                    const uint16_t *source,size_t sourceCapacity,size_t sourceStride,
                                    size_t width,size_t height,PixelOrder sourceOrder,uint8_t dim) {
  if(!validSystemModalDimRows(destination,destinationCapacity,destinationStride,
      source,sourceCapacity,sourceStride,width,height,sourceOrder))return false;
  const BackdropFloorLut lut(dim);
  drawDimSystemModalRows(destination,destinationStride,source,sourceStride,width,height,sourceOrder,lut,255u-dim);
  return true;
}

inline Status tryCopyDimSystemModalRowsParallel(uint16_t *destination,size_t destinationCapacity,size_t destinationStride,
                                                const uint16_t *source,size_t sourceCapacity,size_t sourceStride,
                                                size_t width,size_t height,uint8_t dim){
#if NICE_GFX_UI_SYSTEM_MODAL_DIM_PARALLEL && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
  // The caller excludes overlapping DMA. Full cache-aligned rows keep the
  // worker's writeback clear of the producer's destination rows.
  constexpr size_t minPixelsPerCore=32768;
  if(!width||width!=destinationStride||width!=sourceStride||width%32||
     (reinterpret_cast<uintptr_t>(destination)&63u)||height<2||
     height/2<minPixelsPerCore/width+(minPixelsPerCore%width!=0))return Status::Unsupported;
  if(!validSystemModalDimRows(destination,destinationCapacity,destinationStride,
      source,sourceCapacity,sourceStride,width,height,PixelOrder::Native))return Status::InvalidArgument;
  if(!esp_ptr_external_ram(destination)||!esp_ptr_external_ram(destination+width*height-1))return Status::Unsupported;
  const size_t split=height/2;
  const BackdropFloorLut lut(dim);
  struct Work{
    uint16_t *destination;const uint16_t *source;
    size_t width,height;const BackdropFloorLut &lut;uint32_t keep;
    Status status=Status::IoError;
    static void run(void *context)noexcept{
      auto &job=*static_cast<Work*>(context);
      drawDimSystemModalRows(job.destination,job.width,job.source,job.width,job.width,job.height,
                             PixelOrder::Native,job.lut,job.keep);
      if(esp_cache_msync(job.destination,job.width*job.height*sizeof(uint16_t),ESP_CACHE_MSYNC_FLAG_DIR_C2M)==ESP_OK)
        job.status=Status::Ok;
    }
  } work{destination+split*width,source+split*width,width,height-split,lut,255u-dim};
  auto ticket=platform::system_modal_row_worker::tryBegin(Work::run,&work);
  if(!ticket)return Status::Unsupported;
  drawDimSystemModalRows(destination,width,source,width,width,split,PixelOrder::Native,lut,255u-dim);
  ticket.join();
  return work.status;
#else
  (void)destination;(void)destinationCapacity;(void)destinationStride;
  (void)source;(void)sourceCapacity;(void)sourceStride;(void)width;(void)height;(void)dim;
  return Status::Unsupported;
#endif
}

}}}
