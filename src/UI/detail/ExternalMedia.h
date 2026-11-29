#pragma once
#include "JpegMedia.h"
#include "../../Platform/Common/UiMemory.h"

namespace nice_gfx { namespace htmlui { namespace detail {

inline bool validExternalMedia(const MediaDesc &m) {
  const auto *r=externalResource(m);
  if(!r||!r->path||!*r->path||!r->bytes||r->offset>UINT32_MAX-r->bytes||
     !m.width||!m.height||m.width>4096||m.height>4096||!m.frames||m.frames>300||
     (!m.fps&&r->format!=MediaPjpg)||m.fps>30)return false;
  MediaDesc shape=m;
  shape.bytesPerPixel=r->format;
  if(mediaEncodedJpeg(shape)){
    if(r->bytes>12u*1024u*1024u||uint64_t(m.width)*m.height*2>8388608)return false;
    return mediaPjpg(shape)?m.frames==1&&r->bytes>=22:r->bytes>8+(uint32_t(m.frames)+1)*4;
  }
  if(r->format!=1&&r->format!=2&&!mediaPacked(shape)&&!mediaColorKeyed(shape))return false;
  const size_t frameBytes=mediaFrameBytes(shape);
  return frameBytes<=8388608&&uint64_t(frameBytes)*m.frames+(mediaColorKeyed(shape)?2:0)==r->bytes;
}

// Resolve one frame synchronously. Painters borrow it only until the next
// resolve. Invalidate decoded JPEG cache keys when their compressed entry
// is evicted so a new allocation at the same address cannot match stale data.
class ExternalMediaCache {
 public:
  ExternalMediaCache(ExternalMediaRead reader,void *user,size_t limit):read(reader),context(user),budget(limit){}
  ~ExternalMediaCache(){while(last_)discardLast(nullptr);}
  ExternalMediaCache(const ExternalMediaCache &)=delete;
  ExternalMediaCache &operator=(const ExternalMediaCache &)=delete;
  const ExternalMediaRead read;
  void *const context;
  const size_t budget;
  size_t resident() const { return used_; }
  void beginFrame(JpegMediaCache &jpeg){
    // An animation may be drawn by several independent nodes at different
    // positions in the sequence. Keep every frame sampled in the previous
    // snapshot; older positions need not occupy RAM for the entire clip.
    if(!animations_)return;
    for(Slot *s=first_,*next;s;s=next){
      next=s->next;
      if(s->frames<=1)continue;
      if(!s->sampled)discard(s,&jpeg);
      else s->sampled=false;
    }
  }
  bool overlaps(uintptr_t address,size_t bytes) const {
    for(auto *s=first_;s;s=s->next){
      const uintptr_t begin=reinterpret_cast<uintptr_t>(s);
      if(address>UINTPTR_MAX-bytes||(address<begin+sizeof(Slot)+s->bytes&&begin<address+bytes))return true;
    }
    return false;
  }
  Status resolve(const MediaDesc &m,uint16_t frame,const MediaDesc *&out,JpegMediaCache &jpeg) {
    const auto *r=externalResource(m);
    if(!r||frame>=m.frames)return Status::InvalidArgument;
    for(auto *s=first_;s;s=s->next)if(s->resource==r&&s->frame==frame&&s->frames==m.frames&&
                                       s->media.width==m.width&&s->media.height==m.height){
      if(s!=first_){unlink(s);linkFirst(s);}
      s->sampled=true;out=&s->media;return Status::Ok;
    }
    MediaDesc shape=m;
    shape.bytesPerPixel=r->format;
    size_t prefix=mediaColorKeyed(shape)?2:0;
    size_t payload=r->bytes,offset=0;
    if(mediaJpeg(shape)){
      // Only the container bounds and this frame's two offsets are read.
      uint8_t header[12],range[8],end[4];
      const uint32_t headerBytes=8+(uint32_t(m.frames)+1)*4;
      if(!readSlice(*r,0,header,sizeof header)||!readSlice(*r,8+uint32_t(frame)*4,range,sizeof range)||
         !readSlice(*r,headerBytes-4,end,sizeof end))return Status::IoError;
      const uint32_t start=jpegRead32(range),stop=jpegRead32(range+4);
      if(memcmp(header,"NGJ1",4)||jpegRead32(header+4)!=m.frames||jpegRead32(header+8)!=0||
         jpegRead32(end)!=r->bytes-headerBytes||start>=stop||stop>r->bytes-headerBytes)return Status::InvalidArgument;
      offset=headerBytes+start;payload=stop-start;prefix=16;
    }else if(!mediaPjpg(shape)){
      payload=mediaFrameBytes(shape);
      offset=prefix+size_t(frame)*payload;
    }
    const size_t bytes=prefix+payload;
    const size_t allocation=sizeof(Slot)+bytes;
    if(allocation>budget)return Status::NoMemory;
    while(used_>budget-allocation)discardLast(&jpeg);
    void *memory=allocate(allocation);
    while(!memory&&last_){discardLast(&jpeg);memory=allocate(allocation);}
    if(!memory)return Status::NoMemory;
    Slot *s=new(memory) Slot{};
    uint8_t *data=reinterpret_cast<uint8_t *>(s+1);
    if(mediaJpeg(shape)){
      const uint8_t header[12]={'N','G','J','1',1};
      memcpy(data,header,sizeof header);
      for(unsigned i=0;i<4;++i)data[12+i]=uint8_t(payload>>(8*i));
    }
    const bool key=mediaColorKeyed(shape);
    if((key&&!readSlice(*r,0,data,2))||!readSlice(*r,offset,data+prefix,payload)){
      destroy(s);return Status::IoError;
    }
    shape.frames=1;
    shape.pixels=data;
    if(mediaEncodedJpeg(shape)){
      s->jpeg={data,bytes};
      shape.pixels=reinterpret_cast<const uint8_t *>(&s->jpeg);
      if(!(mediaPjpg(shape)?validPjpgMedia(shape):validJpegMedia(shape))){destroy(s);return Status::InvalidArgument;}
    }
    s->media=shape;s->resource=r;s->frame=frame;s->frames=m.frames;s->bytes=bytes;
    used_+=allocation;if(s->frames>1)++animations_;
    s->sampled=true;linkFirst(s);out=&s->media;return Status::Ok;
  }
 private:
  struct Slot {
    Slot *prev=nullptr,*next=nullptr;size_t bytes=0;uint16_t frame=0,frames=0;bool sampled=false;
    const ExternalMediaResource *resource=nullptr;MediaDesc media{};JpegMediaResource jpeg{};
  };
  Slot *first_=nullptr,*last_=nullptr;
  size_t used_=0,animations_=0;
  static void *allocate(size_t bytes){
#if defined(ESP_PLATFORM) || defined(ESP32) || defined(ARDUINO_ARCH_ESP32)
    // Large SD-backed frames on PSRAM boards belong in external RAM even
    // when that board's ordinary malloc is configured for internal memory.
    if(bytes>=1024&&heap_caps_get_total_size(MALLOC_CAP_SPIRAM))
      return heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#endif
    return platform::allocateRetained(bytes);
  }
  bool readSlice(const ExternalMediaResource &r,size_t offset,void *dst,size_t count) const {
    return offset<=r.bytes&&count<=r.bytes-offset&&read(context,r.path,r.offset+uint32_t(offset),dst,count)==count;
  }
  void unlink(Slot *s){
    if(s->prev)s->prev->next=s->next;else first_=s->next;
    if(s->next)s->next->prev=s->prev;else last_=s->prev;
  }
  void linkFirst(Slot *s){
    s->prev=nullptr;s->next=first_;
    if(first_)first_->prev=s;else last_=s;
    first_=s;
  }
  static void destroy(Slot *s){s->~Slot();platform::freeUiMemory(s);}
  void discard(Slot *s,JpegMediaCache *jpeg){
    unlink(s);
    if(s->frames>1)--animations_;
    if(jpeg&&mediaEncodedJpeg(s->media))jpeg->forgetResource(&s->jpeg);
    used_-=s->bytes+sizeof(Slot);destroy(s);
  }
  void discardLast(JpegMediaCache *jpeg){discard(last_,jpeg);}
};

} } }
