#pragma once
#include "../Compiled.h"
#include "../JpegDecoder.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <algorithm>
#include <memory>
#include <vector>
#include <new>
#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#include <soc/soc_caps.h>
#endif
#if defined(SOC_JPEG_DECODE_SUPPORTED) && SOC_JPEG_DECODE_SUPPORTED
#include <driver/jpeg_decode.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <esp_timer.h>
#include <esp_idf_version.h>
#define NICE_GFX_UI_HAS_HARDWARE_JPEG 1
#else
#define NICE_GFX_UI_HAS_HARDWARE_JPEG 0
#endif
#ifndef NICE_GFX_UI_JPEG_FLASH_DIRECT
#define NICE_GFX_UI_JPEG_FLASH_DIRECT 1
#endif
#if NICE_GFX_UI_HAS_HARDWARE_JPEG && !CONFIG_SECURE_FLASH_ENC_ENABLED && !CONFIG_SPIRAM_ENC_EXEMPT
#if (defined(CONFIG_IDF_TARGET_ESP32P4) && ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(5,5,5)) || (defined(CONFIG_IDF_TARGET_ESP32S31) && ESP_IDF_VERSION_MAJOR == 6 && ESP_IDF_VERSION_MINOR == 1)
#include <esp_private/esp_cache_private.h>
#include <esp_flash_encrypt.h>
#define NICE_GFX_UI_PJPG_UNINITIALIZED_OUTPUT 1
#endif
#endif
// Limit borrowed Flash input to the S31 driver/API revision validated by the
// SDK contract. Other targets/revisions and encrypted builds keep scratch.
#if NICE_GFX_UI_HAS_HARDWARE_JPEG && NICE_GFX_UI_JPEG_FLASH_DIRECT && defined(CONFIG_IDF_TARGET_ESP32S31)
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6,1,0) && !CONFIG_SECURE_FLASH_ENC_ENABLED
#include <esp_memory_utils.h>
#include <esp_efuse.h>
#include <spi_flash_mmap.h>
#include <esp_private/dma2d.h>
#define NICE_GFX_UI_CAN_BORROW_JPEG_FLASH 1
#endif
#endif
#ifndef NICE_GFX_UI_CAN_BORROW_JPEG_FLASH
#define NICE_GFX_UI_CAN_BORROW_JPEG_FLASH 0
#endif
#if NICE_GFX_UI_HAS_HARDWARE_JPEG && defined(CONFIG_IDF_TARGET_ESP32P4)
#include <esp_memory_utils.h>
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6,0,0)
#include <esp_cache.h>
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6,1,0)
#include <esp_private/dma2d.h>
#endif
#else
#include <esp_dma_utils.h>
#endif
#define NICE_GFX_UI_CAN_DECODE_JPEG_FRAMEBUFFER 1
#else
#define NICE_GFX_UI_CAN_DECODE_JPEG_FRAMEBUFFER NICE_GFX_UI_CAN_BORROW_JPEG_FLASH
#endif
namespace nice_gfx { namespace htmlui { namespace detail {
inline bool jpegCanBorrowFlash(const uint8_t *bytes,size_t count){
#if NICE_GFX_UI_CAN_BORROW_JPEG_FLASH
  if(!bytes||!count||count>UINT32_MAX)return false;
  const uintptr_t first=reinterpret_cast<uintptr_t>(bytes);
  if(first>UINTPTR_MAX-(count-1)||esp_efuse_is_flash_encryption_enabled())return false;
  const void *last=reinterpret_cast<const void *>(first+count-1);
  if(!esp_ptr_in_drom(bytes)||!esp_ptr_in_drom(last)||esp_ptr_external_ram(bytes)||esp_ptr_external_ram(last)||
     dma2d_get_buffer_alignment_constraint(bytes)>1)return false;
  const size_t physical=spi_flash_cache2phys(bytes),end=spi_flash_cache2phys(last);
  return physical!=SPI_FLASH_CACHE2PHYS_FAIL&&end!=SPI_FLASH_CACHE2PHYS_FAIL&&end>=physical&&end-physical==count-1;
#else
  (void)bytes;(void)count;return false;
#endif
}
// P4 copies compressed Flash input into its decoder-owned DMA scratch. This
// eligibility check permits immutable look-ahead without claiming direct Flash
// DMA support on the P4 driver or retaining application-owned mutable memory.
inline bool jpegImmutableFramebufferSource(const uint8_t *bytes,size_t count){
#if NICE_GFX_UI_HAS_HARDWARE_JPEG && defined(CONFIG_IDF_TARGET_ESP32P4)
  const uintptr_t at=reinterpret_cast<uintptr_t>(bytes);
  return bytes&&count&&count<=UINT32_MAX&&at<=UINTPTR_MAX-(count-1)&&esp_ptr_in_drom(bytes)&&esp_ptr_in_drom(reinterpret_cast<const void*>(at+count-1));
#else
  return jpegCanBorrowFlash(bytes,count);
#endif
}
inline bool jpegFramebufferAligned(const void *pixels,size_t bytes){
#if NICE_GFX_UI_HAS_HARDWARE_JPEG && defined(CONFIG_IDF_TARGET_ESP32P4)
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6,0,0)
  // IDF 6 removed esp_dma_utils' public helpers. Match the JPEG driver's
  // cache-line (or 4-byte) alignment and DMA2D memory constraints instead.
  size_t alignment=esp_cache_get_line_size_by_addr(pixels);if(!alignment)alignment=4;
  if((reinterpret_cast<uintptr_t>(pixels)&(alignment-1))||(bytes&(alignment-1)))return false;
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6,1,0)
  return dma2d_get_buffer_alignment_constraint(pixels)<=1;
#else
  return true;
#endif
#else
  esp_dma_mem_info_t memory{};memory.dma_alignment_bytes=4;
  return esp_dma_is_buffer_alignment_satisfied(pixels,bytes,memory);
#endif
#elif NICE_GFX_UI_CAN_BORROW_JPEG_FLASH
  (void)bytes;return dma2d_get_buffer_alignment_constraint(pixels)<=1;
#else
  (void)pixels;(void)bytes;return false;
#endif
}
inline uint32_t jpegRead32(const uint8_t *p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
inline uint16_t jpegRead16(const uint8_t *p){return uint16_t(uint16_t(p[0])<<8|p[1]);}
struct JpegHeader {uint16_t width=0,height=0;uint8_t components=0,sampling=0;};
inline bool jpegHeader(const uint8_t *bytes,size_t count,JpegHeader &header,uint8_t components=3){
  if(!bytes||count<4||bytes[0]!=0xff||bytes[1]!=0xd8||bytes[count-2]!=0xff||bytes[count-1]!=0xd9)return false;
  JpegHeader result;size_t offset=2;
  while(offset<count){
    if(bytes[offset++]!=0xff)return false;
    while(offset<count&&bytes[offset]==0xff)++offset;
    if(offset>=count)return false;const uint8_t marker=bytes[offset++];
    if(!marker||marker==0xd8||marker==0xd9||marker==1||(marker>=0xd0&&marker<=0xd7)||count-offset<2)return false;
    const size_t length=jpegRead16(bytes+offset);if(length<2||length>count-offset)return false;
    const uint8_t *payload=bytes+offset+2;
    const bool sof=marker>=0xc0&&marker<=0xcf&&marker!=0xc4&&marker!=0xc8&&marker!=0xcc;
    if(sof){
      if(marker!=0xc0||result.components||length<8||payload[0]!=8)return false;
      result.components=payload[5];if(result.components!=components||length!=size_t(8+3*result.components))return false;
      result.height=jpegRead16(payload+1);result.width=jpegRead16(payload+3);result.sampling=payload[7];
      if(!result.width||!result.height||(result.sampling!=0x11&&result.sampling!=0x21&&result.sampling!=0x22))return false;
    }
    if(marker==0xda){
      if(!result.components||length!=size_t(6+2*result.components)||payload[0]!=result.components||payload[1+2*result.components]||payload[2+2*result.components]!=63||payload[3+2*result.components]||offset+length>=count-2)return false;
      header=result;return true;
    }
    offset+=length;
  }
  return false;
}
inline const JpegMediaResource *jpegResource(const MediaDesc &m){return mediaEncodedJpeg(m)?reinterpret_cast<const JpegMediaResource *>(m.pixels):nullptr;}
inline bool jpegCompiledStillResource(const JpegMediaResource *resource){
#if NICE_GFX_UI_HAS_HARDWARE_JPEG
  if(!resource||!esp_ptr_in_drom(resource)||esp_ptr_external_ram(resource)||
     !resource->data||!resource->bytes||resource->bytes>12u*1024u*1024u)return false;
  const uintptr_t first=reinterpret_cast<uintptr_t>(resource->data);
  if(first>UINTPTR_MAX-(resource->bytes-1))return false;
  const auto *last=reinterpret_cast<const void*>(first+resource->bytes-1);
  return esp_ptr_in_drom(resource->data)&&esp_ptr_in_drom(last)&&
         !esp_ptr_external_ram(resource->data)&&!esp_ptr_external_ram(last);
#else
  (void)resource;
  return false;
#endif
}
inline bool jpegFrame(const MediaDesc &m,uint16_t frame,const uint8_t *&bytes,size_t &count){
  if(!mediaJpeg(m))return false;
  const auto *resource=jpegResource(m);
  if(!resource||!resource->data||resource->bytes<12||resource->bytes>12u*1024u*1024u||reinterpret_cast<uintptr_t>(resource->data)>UINTPTR_MAX-resource->bytes||frame>=m.frames)return false;
  const uint8_t *data=resource->data;if(memcmp(data,"NGJ1",4)||jpegRead32(data+4)!=m.frames)return false;
  const size_t header=8+(size_t(m.frames)+1)*4;
  if(header>resource->bytes||jpegRead32(data+8)!=0||jpegRead32(data+8+size_t(m.frames)*4)!=resource->bytes-header)return false;
  const size_t first=jpegRead32(data+8+size_t(frame)*4),end=jpegRead32(data+8+size_t(frame+1)*4);
  if(first>=end||end>resource->bytes-header)return false;
  bytes=data+header+first;count=end-first;return true;
}
inline bool validJpegMedia(const MediaDesc &m){
  if(!mediaJpeg(m)||!m.pixels||!m.width||!m.height||m.width>4096||m.height>4096||!m.frames||m.frames>300||!m.fps||m.fps>30||uint64_t(m.width)*m.height*2>8388608)return false;
  for(uint16_t frame=0;frame<m.frames;++frame){const uint8_t *bytes=nullptr;size_t count=0;JpegHeader header;
    if(!jpegFrame(m,frame,bytes,count)||!jpegHeader(bytes,count,header)||header.width!=m.width||header.height!=m.height)return false;}
  return true;
}
struct JpegPlanes {
  const uint8_t *color=nullptr,*alpha=nullptr;
  size_t colorBytes=0,alphaBytes=0;
  JpegHeader colorHeader,alphaHeader;
};
inline bool pjpgPlanes(const MediaDesc &m,JpegPlanes &planes){
  constexpr size_t headerSize=22;
  if(!mediaPjpg(m)||m.frames!=1||m.fps>30||!m.width||!m.height||m.width>4096||m.height>4096)return false;
  const auto *resource=jpegResource(m);
  if(!resource||!resource->data||resource->bytes<headerSize||resource->bytes>12u*1024u*1024u||
     reinterpret_cast<uintptr_t>(resource->data)>UINTPTR_MAX-resource->bytes)return false;
  const uint8_t *data=resource->data;
  if(memcmp(data,"_PJPG__",7)||data[7]!=1)return false;
  const uint16_t width=uint16_t(data[8]|uint16_t(data[9])<<8),height=uint16_t(data[10]|uint16_t(data[11])<<8);
  // Studio edge-pads its JPEGs. Draw the descriptor's logical size, but
  // size both DMA planes and interpret their rows using the encoded size.
  if((width!=m.width&&width!=((m.width+15)&~15))||(height!=m.height&&height!=((m.height+15)&~15)))return false;
  planes.colorBytes=jpegRead32(data+12);
  planes.alphaBytes=jpegRead32(data+16);
  const size_t payload=resource->bytes-headerSize;
  if(!planes.colorBytes||planes.colorBytes>payload||planes.alphaBytes!=payload-planes.colorBytes)return false;
  if(uint64_t((width+15)&~15)*((height+15)&~15)*(planes.alphaBytes?3:2)>8388608)return false;
  planes.color=data+headerSize;
  if(!jpegHeader(planes.color,planes.colorBytes,planes.colorHeader)||
     planes.colorHeader.width!=width||planes.colorHeader.height!=height)return false;
  planes.alpha=planes.alphaBytes?planes.color+planes.colorBytes:nullptr;
  return !planes.alpha||(jpegHeader(planes.alpha,planes.alphaBytes,planes.alphaHeader,1)&&
         planes.alphaHeader.width==width&&planes.alphaHeader.height==height);
}
inline bool validPjpgMedia(const MediaDesc &m){
  JpegPlanes planes;
  return pjpgPlanes(m,planes);
}
// SDK revisions may return visible or MCU-padded RGB565 output. YUV422
// uses16x8 MCUs and YUV444 uses8x8; the allocation uses the16x16 upper bound.
inline bool jpegOutputStride(size_t width,size_t height,uint8_t sampling,size_t written,size_t capacity,size_t &stride,size_t pixelBytes=2){
  if(!width||!height||width>4096||height>4096||written>capacity)return false;
  const size_t blockX=size_t(sampling>>4)*8,blockY=size_t(sampling&15)*8;
  if((sampling!=0x11&&sampling!=0x21&&sampling!=0x22)||!blockX||!blockY)return false;
  const size_t mw=(width+blockX-1)/blockX*blockX,mh=(height+blockY-1)/blockY*blockY;
  const size_t pw=(width+15)&~size_t(15),ph=(height+15)&~size_t(15);
  const size_t layouts[][2]={{mw,mh},{pw,ph},{mw,height},{width,mh},{pw,height},{width,ph},{width,height}};
  for(const auto &layout:layouts)if(layout[0]*layout[1]*pixelBytes==written&&layout[0]>=width&&layout[1]>=height){stride=layout[0]*pixelBytes;return true;}
  return false;
}
// Bounded per-instance decode scratch belongs to one View owner task. It is never
// exposed as an immutable Image: painters copy it into their leased tile or
// framebuffer synchronously. Independent instances keep separate current frames;
// shared bindings retain their slot across routes. All slots share one engine
// and DMA input scratch, with an8MiB default LRU output budget.
class JpegMediaCache {
 public:
  struct FramebufferPlan {const uint8_t *bytes=nullptr;size_t count=0;uint16_t width=0,height=0;uint8_t sampling=0;};
  explicit JpegMediaCache(size_t budget=8388608):budget_(budget){}
  ~JpegMediaCache(){release();}
  JpegMediaCache(const JpegMediaCache &)=delete;
  JpegMediaCache &operator=(const JpegMediaCache &)=delete;
  bool available()const{return handler_||NICE_GFX_UI_HAS_HARDWARE_JPEG;}
  void forgetResource(const JpegMediaResource *resource){
    for(auto &slot:slots_)if(slot->cached==resource)slot->cached=nullptr;
  }
  bool available(const MediaDesc &m)const{
    if(!available())return false;
    if(!mediaPjpg(m)||alphaHandler_||NICE_GFX_UI_HAS_HARDWARE_JPEG)return true;
    JpegPlanes planes;
    return pjpgPlanes(m,planes)&&!planes.alpha;
  }
  void configure(JpegDecodeHandler handler,void *context,JpegAlphaDecodeHandler alphaHandler=nullptr){
    handler_=handler;context_=context;alphaHandler_=alphaHandler;
    for(auto &slot:slots_)slot->cached=nullptr;
  }
  JpegDecodeHandler handler()const{return handler_;}void *context()const{return context_;}
  JpegAlphaDecodeHandler alphaHandler()const{return alphaHandler_;}
  const void *pixels()const{return slots_.empty()?nullptr:slots_[0]->pixels;}
  size_t capacity()const{return slots_.empty()?0:slots_[0]->capacity;}
  bool overlaps(uintptr_t begin,size_t bytes)const{
    const auto overlap=[&](const void *memory,size_t size){if(!memory||!size)return false;const uintptr_t at=reinterpret_cast<uintptr_t>(memory);return at>UINTPTR_MAX-size||begin>UINTPTR_MAX-bytes||(at<begin+bytes&&begin<at+size);};
    if(overlap(input_,inputBytes_))return true;for(const auto &slot:slots_)if(overlap(slot->pixels,slot->capacity))return true;return false;
  }
  JpegMediaStats stats()const{auto result=stats_;result.outputBytes=outputBytes_;result.inputBytes=inputBytes_;result.cachedInstances=slots_.size();result.cacheBudgetBytes=budget_;return result;}
  void releasePage(uint16_t page){
    // View keys unshared instances by page and node, with the low bit
    // reserved for shared playback groups. Immutable stills are global too.
    slots_.erase(std::remove_if(slots_.begin(),slots_.end(),[&](const auto &slot){
      if(slot->sharedStill||(slot->instance&1)||(slot->instance>>33)!=page)return false;
      if(lastSlot_==slot.get())lastSlot_=nullptr;
      outputBytes_-=slot->capacity;freeMemory(slot->pixels);return true;
    }),slots_.end());
  }
  // Pure structural/input preflight. A plan never owns or retains an LCD
  // buffer, and external output never enters a decoded-image cache slot.
  bool planFramebuffer(const MediaDesc &m,uint16_t frame,FramebufferPlan &plan)const{
    plan=FramebufferPlan{};
#if NICE_GFX_UI_CAN_DECODE_JPEG_FRAMEBUFFER
    if(handler_||mediaPjpg(m)||!m.width||!m.height||(m.width&15)||(m.height&15))return false;
    const uint8_t *bytes=nullptr;size_t count=0;JpegHeader header;
    if(!jpegFrame(m,frame,bytes,count)||!jpegHeader(bytes,count,header)||header.width!=m.width||header.height!=m.height||!jpegImmutableFramebufferSource(bytes,count))return false;
    plan={bytes,count,m.width,m.height,header.sampling};return true;
#else
    (void)m;(void)frame;return false;
#endif
  }
  Status decodeFramebuffer(const FramebufferPlan &plan,JpegDecodeTarget &target){
#if NICE_GFX_UI_CAN_DECODE_JPEG_FRAMEBUFFER
    const size_t bytes=size_t(plan.width)*plan.height*2;
    const uintptr_t at=reinterpret_cast<uintptr_t>(target.pixels);
    if(handler_||!plan.bytes||!plan.count||!plan.width||!plan.height||(plan.width&15)||(plan.height&15)||
       !target.pixels||(at&63)||(bytes&63)||target.capacityBytes!=bytes||target.strideBytes!=size_t(plan.width)*2||
       target.width!=plan.width||target.height!=plan.height||at>UINTPTR_MAX-bytes||overlaps(at,bytes)||
       !esp_ptr_external_ram(target.pixels)||!esp_ptr_external_ram(reinterpret_cast<const void *>(at+bytes-1))||
       !jpegFramebufferAligned(target.pixels,bytes)||!jpegImmutableFramebufferSource(plan.bytes,plan.count))return Status::Unsupported;
    const auto original=target;const Status status=hardware(plan.bytes,plan.count,target,plan.sampling);
    if(status!=Status::Ok)return failed(status);
    if(target.pixels!=original.pixels||target.capacityBytes!=bytes||target.strideBytes!=size_t(plan.width)*2||target.width!=plan.width||target.height!=plan.height)return failed(Status::IoError);
    ++stats_.decodedFrames;++stats_.directFramebufferFrames;return Status::Ok;
#else
    (void)plan;(void)target;return Status::Unsupported;
#endif
  }
  Status resolve(const MediaDesc &m,uint16_t frame,JpegDecodeTarget &out,uint64_t instance=0){
    const auto *resource=jpegResource(m);
    // Repainting the same image does not require rechecking flash eligibility
    // or walking the LRU. Only immutable flash stills can serve another node.
    if(resource&&lastSlot_&&(lastSlot_->instance==instance||lastSlot_->sharedStill==resource)&&
       lastSlot_->matches(resource,m,frame))return useCached(*lastSlot_,instance,out);
    // Reuse an immutable, compiled still across routes and controls. Don't
    // share playback slots, caller-owned RAM resources, or custom decoders.
    const auto *sharedStill=!handler_&&!alphaHandler_&&m.frames==1&&jpegCompiledStillResource(resource)?resource:nullptr;
    Slot *slot=nullptr;
    for(auto &entry:slots_)if(sharedStill?entry->sharedStill==sharedStill:!entry->sharedStill&&entry->instance==instance){
      slot=entry.get();break;
    }
    if(slot&&resource&&slot->matches(resource,m,frame))return useCached(*slot,instance,out);
    JpegPlanes planes;
    if(mediaPjpg(m)){
      if(frame||!pjpgPlanes(m,planes))return failed(Status::InvalidArgument);
    }else if(!jpegFrame(m,frame,planes.color,planes.colorBytes)||!jpegHeader(planes.color,planes.colorBytes,planes.colorHeader)||
             planes.colorHeader.width!=m.width||planes.colorHeader.height!=m.height)return failed(Status::InvalidArgument);
    if(!available()||(planes.alpha&&!alphaHandler_&&!NICE_GFX_UI_HAS_HARDWARE_JPEG))return failed(Status::Unsupported);
    const size_t alignedWidth=(size_t(planes.colorHeader.width)+15)&~size_t(15);
    const size_t alignedHeight=(size_t(planes.colorHeader.height)+15)&~size_t(15);
    const size_t pixelBytes=planes.alpha?3:2;
    if(alignedWidth>8388608u/pixelBytes/alignedHeight||alignedWidth>SIZE_MAX/pixelBytes/alignedHeight)return failed(Status::InvalidArgument);
    const size_t planePixels=alignedWidth*alignedHeight,required=planePixels*pixelBytes;
    if(required>budget_)return failed(Status::NoMemory);
    if(!slot){std::unique_ptr<Slot> fresh(new(std::nothrow) Slot);if(!fresh)return failed(Status::NoMemory);fresh->instance=instance;fresh->sharedStill=sharedStill;slot=fresh.get();slots_.push_back(std::move(fresh));}
    bool uninitializedOutput=false;
    if(required>slot->capacity||(required<=SIZE_MAX/2&&slot->capacity>required*2)){
      outputBytes_-=slot->capacity;freeMemory(slot->pixels);slot->pixels=nullptr;slot->capacity=0;slot->cached=nullptr;
      if(!makeRoom(required,slot))return failed(Status::NoMemory);
      size_t allocated=0;
      const auto allocateOutput=[&]()->void *{
#if NICE_GFX_UI_PJPG_UNINITIALIZED_OUTPUT
        // Only a compiled, MCU-aligned PJPG covers the complete allocation
        // with two synchronous hardware writes. Keep all other SDK allocations.
        if(sharedStill&&planes.alpha&&planes.colorHeader.width==alignedWidth&&planes.colorHeader.height==alignedHeight&&
           !esp_flash_encryption_enabled()){
          size_t alignment=0;
          if(esp_cache_get_alignment(MALLOC_CAP_SPIRAM,&alignment)==ESP_OK && alignment){
            alignment=std::max<size_t>(alignment,16);
            if(planePixels%alignment==0){
              void *memory=heap_caps_aligned_alloc(alignment,required,MALLOC_CAP_SPIRAM);
              if(memory){uninitializedOutput=true;allocated=required;return memory;}
            }
          }
        }
#endif
        return allocate(required,false,allocated);
      };
      void *memory=allocateOutput();
      while(!memory&&evictOldest(slot)){
        ++stats_.allocationPressureEvictions;
        memory=allocateOutput();
      }
      if(!memory)return discardEmptySlot(slot);
      if(allocated>budget_||!makeRoom(allocated,slot)){freeMemory(memory);return discardEmptySlot(slot);}
      slot->pixels=static_cast<uint16_t *>(memory);slot->capacity=allocated;outputBytes_+=allocated;
    }
    slot->used=++clock_;slot->cached=nullptr;
    const auto failedPlane=[&](Status error) {
      // The slot remains reusable on error, including by an injected decoder.
      // Never expose uninitialized allocator contents through that later lease.
      if(uninitializedOutput)memset(slot->pixels,0,slot->capacity);
      return failed(error);
    };
    const auto &header=planes.colorHeader;
    // The padded RGB565 plane occupies a multiple of 512 bytes, preserving the
    // decoder allocator's DMA alignment for the following A8 plane.
    const size_t colorCapacity=planes.alpha?planePixels*2:slot->capacity;
    JpegDecodeTarget target{slot->pixels,colorCapacity,size_t(header.width)*2,header.width,header.height};
    Status status=handler_?handler_(context_,planes.color,planes.colorBytes,target):
      hardware(planes.color,planes.colorBytes,target,header.sampling,false,alphaHandler_?0:planes.alphaBytes);
    if(status!=Status::Ok)return failedPlane(status);
    if(target.pixels!=slot->pixels||target.capacityBytes!=colorCapacity||target.width!=header.width||target.height!=header.height||
       (target.strideBytes&1)||!planeFits(colorCapacity,target.strideBytes,size_t(header.width)*2,header.height))return failedPlane(Status::InvalidArgument);
    target.alpha=nullptr;target.alphaStrideBytes=0;
    if(planes.alpha){
      auto *alpha=reinterpret_cast<uint8_t *>(slot->pixels)+colorCapacity;
      const size_t alphaCapacity=alphaHandler_?slot->capacity-colorCapacity:planePixels;
      JpegDecodeTarget gray{reinterpret_cast<uint16_t *>(alpha),alphaCapacity,header.width,header.width,header.height};
      status=alphaHandler_?alphaHandler_(context_,planes.alpha,planes.alphaBytes,alpha,alphaCapacity,header.width,header.height,gray.strideBytes):
                           hardware(planes.alpha,planes.alphaBytes,gray,planes.alphaHeader.sampling,true);
      if(status!=Status::Ok)return failedPlane(status);
      if(!planeFits(alphaCapacity,gray.strideBytes,header.width,header.height))return failedPlane(Status::InvalidArgument);
      target.alpha=alpha;target.alphaStrideBytes=gray.strideBytes;
    }
    target.width=m.width;target.height=m.height;
    slot->cached=resource;slot->frame=frame;slot->format=m.bytesPerPixel;slot->image=target;lastSlot_=slot;
    ++stats_.decodedFrames;out=target;return Status::Ok;
  }
  struct OutputDeleter {
    void operator()(uint16_t *pixels) const { freeMemory(pixels); }
  };
  using OwnedOutput=std::unique_ptr<uint16_t,OutputDeleter>;
  // Transfer an entire successful result, including its A8 plane. Immutable
  // sprite banks can keep it across future decodes and cache evictions.
  OwnedOutput takeOutput(const JpegDecodeTarget &image){
    if(!lastSlot_||!lastSlot_->cached||lastSlot_->pixels!=image.pixels)return {};
    auto at=std::find_if(slots_.begin(),slots_.end(),[this](const auto &slot){return slot.get()==lastSlot_;});
    if(at==slots_.end())return {};
    OwnedOutput output(lastSlot_->pixels);
    outputBytes_-=lastSlot_->capacity;
    lastSlot_=nullptr;
    slots_.erase(at);
    return output;
  }
 private:
  struct Slot {
    uint64_t instance=0,used=0;uint16_t *pixels=nullptr;size_t capacity=0;
    const JpegMediaResource *cached=nullptr,*sharedStill=nullptr;uint16_t frame=0;uint8_t format=0;JpegDecodeTarget image;
    bool matches(const JpegMediaResource *resource,const MediaDesc &m,uint16_t wantedFrame)const{
      return resource==cached&&m.bytesPerPixel==format&&wantedFrame==frame&&m.width==image.width&&m.height==image.height;
    }
  };
  Status useCached(Slot &slot,uint64_t instance,JpegDecodeTarget &out){
    ++stats_.cacheHits;if(slot.sharedStill&&slot.instance!=instance)++stats_.sharedStillHits;
    slot.used=++clock_;lastSlot_=&slot;out=slot.image;return Status::Ok;
  }
  static bool planeFits(size_t capacity,size_t stride,size_t rowBytes,size_t rows){
    return rows&&rowBytes&&stride>=rowBytes&&stride<=capacity&&(rows-1)<=(capacity-rowBytes)/stride;
  }
  Status failed(Status status){++stats_.decodeFailures;return status;}
  Status discardEmptySlot(Slot *slot){
    if(lastSlot_==slot)lastSlot_=nullptr;
    for(auto at=slots_.begin();at!=slots_.end();++at)if(at->get()==slot){slots_.erase(at);break;}
    return failed(Status::NoMemory);
  }
  bool evictOldest(Slot *keep){
    size_t oldest=slots_.size();
    for(size_t i=0;i<slots_.size();++i){
      const auto &slot=slots_[i];
      if(slot.get()!=keep&&slot->capacity&&(oldest==slots_.size()||slot->used<slots_[oldest]->used))oldest=i;
    }
    if(oldest==slots_.size())return false;
    auto &slot=*slots_[oldest];if(lastSlot_==&slot)lastSlot_=nullptr;
    outputBytes_-=slot.capacity;freeMemory(slot.pixels);
    slots_.erase(slots_.begin()+oldest);++stats_.evictedInstances;
    return true;
  }
  bool makeRoom(size_t bytes,Slot *keep){
    if(bytes>budget_)return false;
    while(outputBytes_>budget_-bytes)if(!evictOldest(keep))return false;
    return true;
  }
  static void *allocate(size_t bytes,bool input,size_t &allocated){
#if NICE_GFX_UI_HAS_HARDWARE_JPEG
    jpeg_decode_memory_alloc_cfg_t config{};config.buffer_direction=input?JPEG_DEC_ALLOC_INPUT_BUFFER:JPEG_DEC_ALLOC_OUTPUT_BUFFER;
    void *memory=jpeg_alloc_decoder_mem(bytes,&config,&allocated);if(memory&&allocated<bytes){heap_caps_free(memory);return nullptr;}return memory;
#else
    (void)input;allocated=bytes;return ::malloc(bytes);
#endif
  }
  static void freeMemory(void *memory){
#if NICE_GFX_UI_HAS_HARDWARE_JPEG
    heap_caps_free(memory);
#else
    ::free(memory);
#endif
  }
  Status hardware(const uint8_t *bytes,size_t count,JpegDecodeTarget &target,uint8_t sampling,bool grayscale=false,size_t nextPlaneBytes=0){
#if NICE_GFX_UI_HAS_HARDWARE_JPEG
    if(count>UINT32_MAX||target.capacityBytes>UINT32_MAX)return Status::InvalidArgument;
    if(!engine_){jpeg_decode_engine_cfg_t config{};config.timeout_ms=1000;const auto status=jpeg_new_decoder_engine(&config,&engine_);if(status!=ESP_OK)return status==ESP_ERR_NO_MEM?Status::NoMemory:Status::IoError;}
    const bool direct=jpegCanBorrowFlash(bytes,count);const uint8_t *bitStream=bytes;
    const auto copyInput=[&]()->Status{
      const size_t needed=NICE_GFX_UI_CAN_BORROW_JPEG_FLASH?count:std::max(count,nextPlaneBytes);
      if(needed>inputBytes_){size_t allocated=0;void *memory=allocate(needed,true,allocated);if(!memory)return Status::NoMemory;freeMemory(input_);input_=static_cast<uint8_t *>(memory);inputBytes_=allocated;}
      const int64_t copyAt=esp_timer_get_time();
      // The SDK programs the DMA descriptor from stream_size, not scratch capacity.
      memcpy(input_,bytes,count);
      stats_.copyMicros+=uint64_t(esp_timer_get_time()-copyAt);stats_.copiedInputBytes+=count;++stats_.copiedInputCalls;
      bitStream=input_;return Status::Ok;
    };
    if(!direct){const Status copied=copyInput();if(copied!=Status::Ok)return copied;}
    else ++stats_.directFlashCalls;
    jpeg_decode_cfg_t config{};config.output_format=grayscale?JPEG_DECODE_OUT_FORMAT_GRAY:JPEG_DECODE_OUT_FORMAT_RGB565;
    // SDK BGR means native little-endian RGB565 words (same convention as
    // the existing Korvo Map JPEG adapter's verified four-color fixture).
    config.rgb_order=JPEG_DEC_RGB_ELEMENT_ORDER_BGR;config.conv_std=JPEG_YUV_RGB_CONV_STD_BT601;
    // The driver consumes bitStream synchronously. Its immutable compiled
    // resource remains leased by the View snapshot until this call returns.
    uint32_t written=0;
    const auto process=[&]()->esp_err_t{
      const int64_t decodeAt=esp_timer_get_time();++stats_.hardwareDecodeCalls;
      const auto status=jpeg_decoder_process(engine_,&config,bitStream,uint32_t(count),reinterpret_cast<uint8_t *>(target.pixels),uint32_t(target.capacityBytes),&written);
      stats_.decodeMicros+=uint64_t(esp_timer_get_time()-decodeAt);return status;
    };
    auto status=process();
    // A driver revision may impose an additional input restriction. An
    // argument rejection occurs before its DMA transaction; retry once using
    // the original scratch path without reporting a failed decoded frame.
    if(direct&&status==ESP_ERR_INVALID_ARG){
      ++stats_.directFlashFallbacks;const Status copied=copyInput();if(copied!=Status::Ok)return copied;
      status=process();
    }
    if(status!=ESP_OK)return status==ESP_ERR_NO_MEM?Status::NoMemory:status==ESP_ERR_NOT_SUPPORTED?Status::Unsupported:Status::IoError;
    if(!jpegOutputStride(target.width,target.height,sampling,written,target.capacityBytes,target.strideBytes,grayscale?1:2))return Status::IoError;
    return Status::Ok;
#else
    (void)bytes;(void)count;(void)target;(void)sampling;(void)grayscale;(void)nextPlaneBytes;return Status::Unsupported;
#endif
  }
  void release(){for(auto &slot:slots_)freeMemory(slot->pixels);slots_.clear();freeMemory(input_);
#if NICE_GFX_UI_HAS_HARDWARE_JPEG
    if(engine_)jpeg_del_decoder_engine(engine_);
#endif
  }
  std::vector<std::unique_ptr<Slot>> slots_;Slot *lastSlot_=nullptr;size_t budget_=8388608,outputBytes_=0;uint64_t clock_=0;
  uint8_t *input_=nullptr;size_t inputBytes_=0;
  JpegDecodeHandler handler_=nullptr;JpegAlphaDecodeHandler alphaHandler_=nullptr;void *context_=nullptr;JpegMediaStats stats_;
#if NICE_GFX_UI_HAS_HARDWARE_JPEG
  jpeg_decoder_handle_t engine_=nullptr;
#endif
};
} } }
