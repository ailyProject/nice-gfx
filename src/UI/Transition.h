#pragma once
#include "Animation.h"

namespace nice_gfx { namespace htmlui {
struct TransitionSample { int32_t outX, outY, inX, inY; uint8_t opacity; bool active; };
struct TransitionPhaseSample { int32_t x, y; uint8_t opacity; bool active; };
inline bool validTransition(const TransitionDesc &a) {
  return uint8_t(a.effect)<=uint8_t(TransitionEffect::ZoomIn) && a.grain>=1&&a.grain<=8&&
    uint8_t(a.easing)<=uint8_t(AnimationEasing::EaseInOut) &&
    (a.effect==TransitionEffect::None || (a.duration>=1 && a.duration<=60000));
}
// 10-bit progress, matching html-ui/transition.js. Back reverses slide direction.
inline TransitionSample sampleTransition(const TransitionDesc &a,uint32_t elapsed,int32_t width,int32_t height,bool reverse=false) {
  TransitionSample s{0,0,0,0,255,false};
  if(a.effect==TransitionEffect::None||!a.duration)return s;
  const uint32_t progress=elapsed>=a.duration?1024:(elapsed<<10)/a.duration;
  const int32_t q=int32_t(animation_detail::easeQ10(progress,a.easing));
  s.active=elapsed<a.duration;
  if(a.effect==TransitionEffect::Fade||a.effect==TransitionEffect::Dissolve||a.effect==TransitionEffect::ZoomIn)s.opacity=uint8_t(255*q/1024);
  else {
    const bool vertical=a.effect==TransitionEffect::SlideUp||a.effect==TransitionEffect::SlideDown;
    const int32_t distance=vertical?height:width;
    const int sign=(a.effect==TransitionEffect::SlideRight||a.effect==TransitionEffect::SlideDown?-1:1)*(reverse?-1:1);
    // Split before multiplying: exact truncation toward zero for any int32
    // distance, including negative/large standalone API inputs, without int64.
    const int32_t step=(distance/1024)*q+(distance%1024)*q/1024;
    if(vertical){s.outY=-sign*step;s.inY=sign*(distance-step);}
    else{s.outX=-sign*step;s.inX=sign*(distance-step);}
  }
  return s;
}
// A single page over the destination background. The sampler above handles
// paired incoming/outgoing transitions used without page overrides.
inline TransitionPhaseSample sampleTransitionPhase(const TransitionDesc &a,uint32_t elapsed,int32_t width,int32_t height,bool entering,bool reverse=false) {
  const TransitionSample s=sampleTransition(a,elapsed,width,height,reverse);
  return {entering?s.inX:s.outX,entering?s.inY:s.outY,
    uint8_t(!entering&&(a.effect==TransitionEffect::Fade||a.effect==TransitionEffect::Dissolve||a.effect==TransitionEffect::ZoomIn)?255-s.opacity:s.opacity),s.active};
}
inline int32_t zoomTransitionExtent(int32_t size,uint8_t progress) {
  // 22% to 100%, quantized once per tile. Match the preview's integer bounds.
  const int32_t fraction=22*255+78*int32_t(progress);
  const int32_t extent=int32_t(int64_t(size)*fraction/(100*255));
  return extent>0?extent:1;
}
// Both rectangles are in the same viewport coordinates and source is clipped
// to viewport. Interpolating its four edges keeps every larger pose containing
// the previous one, including integer rounding on the way to full size.
inline Rect anchoredZoomTransitionRect(Rect viewport,Rect source,uint8_t progress) {
  const auto edge=[progress](int32_t from,int32_t to) {
    return int32_t((int64_t(from)*(255-progress)+int64_t(to)*progress+127)/255);
  };
  const int32_t left=edge(source.x,viewport.x),top=edge(source.y,viewport.y);
  const int32_t right=edge(source.x+source.width,viewport.x+viewport.width);
  const int32_t bottom=edge(source.y+source.height,viewport.y+viewport.height);
  return {left,top,right-left,bottom-top};
}
// Stateless spatial random order: stable across tiles/cache/frame cadence and
// deterministic for replay when the same seed is authored. Grain groups pixels.
inline bool dissolveIncoming(int32_t x,int32_t y,uint8_t coverage,uint32_t seed,uint8_t grain=1) {
  if(!coverage)return false;if(coverage==255)return true;
  uint32_t value=seed^(uint32_t(x/grain)*0x9e3779b9u)^(uint32_t(y/grain)*0x85ebca6bu);
  value^=value>>16;value*=0x7feb352du;value^=value>>15;value*=0x846ca68bu;value^=value>>16;
  return (value>>24)<coverage;
}
} }
