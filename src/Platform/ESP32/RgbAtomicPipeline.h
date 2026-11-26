#pragma once
#include "../../Display/DirtyRegions.h"
#include "../../Display/Transport.h"
#include <stdint.h>

namespace nice_gfx { namespace detail {
// UI-owner state only. The ISR reports a completed submission separately;
// acknowledge() is called by the producer after consuming that exact fence.
class RgbAtomicPipeline {
 public:
  static constexpr uint8_t None=255,BufferCount=3;
  RgbAtomicPipeline(){stale_[front_].full=false;}
  uint8_t front()const{return front_;}uint8_t pending()const{return pending_;}
  uint8_t drawing()const{return drawing_;}uint8_t latest()const{return latest_;}
  uint32_t generation()const{return generation_;}bool faulted()const{return faulted_;}
  bool acquire(){
    if(faulted_)return false;if(drawing_!=None)return true;
    for(uint8_t i=0;i<BufferCount;++i)if(i!=front_&&i!=pending_){drawing_=i;return true;}
    return false;
  }
  bool acknowledge(){if(faulted_||pending_==None)return false;front_=pending_;pending_=None;return true;}
  bool canSubmit()const{return !faulted_&&drawing_!=None&&pending_==None;}
  bool submit(const DirtyRect &full={},const DirtyRect *damage=nullptr,size_t count=0){
    if(!canSubmit())return false;
    pending_=latest_=drawing_;drawing_=None;
    stale_[latest_].full=false;stale_[latest_].regions.clear();
    const bool known=damage&&count&&!full.x&&!full.y&&full.width>0&&full.height>0&&
        full.width<=UINT16_MAX&&full.height<=UINT16_MAX;
    for(uint8_t i=0;i<BufferCount;++i){
      if(i==latest_||stale_[i].full)continue;
      if(!known){stale_[i].full=true;stale_[i].regions.clear();continue;}
      for(size_t n=0;n<count;++n)stale_[i].regions.add(damage[n],uint16_t(full.width),uint16_t(full.height));
    }
    if(!++generation_)++generation_;return true;
  }
  // An abort never changes the front, pending frame, latest base or generation.
  // It may leave incomplete writes in the drawing buffer, so rebase that
  // buffer conservatively on its next acquisition.
  void abort(){
    if(drawing_==None)return;
    stale_[drawing_].full=true;stale_[drawing_].regions.clear();drawing_=None;
  }
  void poison(){faulted_=true;}
  // The selected drawing buffer only differs from the newest accepted frame
  // inside its own stale regions. The next paint replaces declared damage.
  template<size_t Capacity> size_t inheritanceForDrawing(const DirtyRect &full,
      const DirtyRect *damage,size_t count,DirtyRect (&needed)[Capacity],DirtyRect (&next)[Capacity])const{
    if(drawing_==None||!damage||!count||stale_[drawing_].full||stale_[drawing_].regions.size()>Capacity)
      return inheritance(full,damage,count,needed,next);
    const auto &regions=stale_[drawing_].regions;
    for(size_t i=0;i<regions.size();++i)needed[i]=regions[i];
    return subtractDamage(full,damage,count,needed,next,regions.size(),nullptr);
  }
  // Conservative inheritance for an unknown target. Use the newest accepted
  // frame (possibly pending), never the older displayed front.
  template<size_t Capacity> static size_t inheritance(const DirtyRect &full,
      const DirtyRect *damage,size_t count,DirtyRect (&needed)[Capacity],DirtyRect (&next)[Capacity]
#if NICE_GFX_P4_NATIVE_PRESENTATION_HISTORY_COALESCE
      ,bool *capacityFallback=nullptr
#endif
      ){
    static_assert(Capacity>0,"inheritance scratch required");
#if NICE_GFX_P4_NATIVE_PRESENTATION_HISTORY_COALESCE
    if(capacityFallback)*capacityFallback=false;
#else
    bool *capacityFallback=nullptr;
#endif
    needed[0]=full;
    return subtractDamage(full,damage,count,needed,next,1,capacityFallback);
  }
  template<size_t Capacity> static size_t inheritance(const DirtyRect &full,
      const DirtyRect *damage,size_t count,DirtyRect (&needed)[Capacity]){
    DirtyRect next[Capacity];return inheritance(full,damage,count,needed,next);
  }
 private:
  template<size_t Capacity> static size_t subtractDamage(const DirtyRect &full,
      const DirtyRect *damage,size_t count,DirtyRect (&needed)[Capacity],DirtyRect (&next)[Capacity],
      size_t used,bool *capacityFallback){
    if(!count||!damage)return used;
    for(size_t cut=0;cut<count;++cut){size_t n=0;bool overflow=false;const auto &b=damage[cut];
      if(!used)break;
      for(size_t i=0;i<used&&!overflow;++i){const auto &a=needed[i];
        const int32_t left=a.x>b.x?a.x:b.x,top=a.y>b.y?a.y:b.y;
        const int32_t right=a.x+a.width<b.x+b.width?a.x+a.width:b.x+b.width;
        const int32_t bottom=a.y+a.height<b.y+b.height?a.y+a.height:b.y+b.height;
        const auto add=[&](int32_t x,int32_t y,int32_t w,int32_t h){if(w<=0||h<=0)return;
          if(n==Capacity){overflow=true;return;}next[n++]=DirtyRect(x,y,w,h);};
        if(right<=left||bottom<=top)add(a.x,a.y,a.width,a.height);
        else {add(a.x,a.y,a.width,top-a.y);add(a.x,bottom,a.width,a.y+a.height-bottom);
          add(a.x,top,left-a.x,bottom-top);add(right,top,a.x+a.width-right,bottom-top);}
      }
      if(overflow){
        if(capacityFallback)*capacityFallback=true;
        needed[0]=full;return 1;
      }
      used=n;for(size_t i=0;i<n;++i)needed[i]=next[i];
    }
    return used;
  }
  struct BufferHistory {DirtyRegions<16> regions;bool full=true;};
  BufferHistory stale_[BufferCount];
  uint8_t front_=0,pending_=None,drawing_=None,latest_=0;
  uint32_t generation_=0;bool faulted_=false;
};
}}
