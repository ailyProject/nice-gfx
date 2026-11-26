#pragma once

#include "../Compiled.h"
#include "../../Core/CachedZoomSampling.h"
#include "Rgb565Blend.h"
#include "../../Display/Transport.h"
#include <algorithm>

namespace nice_gfx { namespace htmlui { namespace detail {

using rgb565_zoom::cachedZoomStepX;
using rgb565_zoom::cachedZoomSourceX;
using rgb565_zoom::cachedZoomSourceY;

template<bool Swap>
inline uint16_t cachedZoomWord(uint16_t value) {
  return Swap ? uint16_t((value<<8)|(value>>8)) : value;
}
template<bool Swap>
inline void cachedZoomCopy(uint16_t *output,const uint16_t *input,size_t count) {
  if (!Swap) {
    memcpy(output,input,count*sizeof(uint16_t));
    return;
  }
  for (;count>=2;count-=2,input+=2,output+=2) {
    uint32_t pair;
    memcpy(&pair,input,sizeof(pair));
    pair=rgb565_blend::swapPairBytes(pair);
    memcpy(output,&pair,sizeof(pair));
  }
  if (count) *output=cachedZoomWord<Swap>(*input);
}

// The order is selected before painting any rows. Sample in independent
// groups so address calculations can overlap each other on the processor.
template<bool Swap>
inline void cachedZoomRow(uint16_t *output,const uint16_t *input,uint32_t phase,uint32_t step,size_t count) {
  if (step==65536u) {
    cachedZoomCopy<Swap>(output,input+(phase>>16),count);
    return;
  }
  const uint32_t twice=step*2u,three=step*3u,four=step*4u;
  while (count>=4) {
    const uint16_t a=input[phase>>16];
    const uint16_t b=input[(phase+step)>>16];
    const uint16_t c=input[(phase+twice)>>16];
    const uint16_t d=input[(phase+three)>>16];
    output[0]=cachedZoomWord<Swap>(a);output[1]=cachedZoomWord<Swap>(b);
    output[2]=cachedZoomWord<Swap>(c);output[3]=cachedZoomWord<Swap>(d);
    phase+=four;output+=4;count-=4;
  }
  for (;count;--count,++output,phase+=step) *output=cachedZoomWord<Swap>(input[phase>>16]);
}

template<bool Swap>
inline void paintCachedZoom565(const Rect &viewport,const Rect &window,const DirtyRect &tile,
                               uint16_t *output,size_t stride,const uint16_t *incoming,
                               const uint16_t *outgoing,size_t sourceStride,uint16_t background) {
  const int32_t tileRight=tile.x+tile.width,tileBottom=tile.y+tile.height;
  const int32_t left=std::max(tile.x,window.x),right=std::min(tileRight,window.x+window.width);
  const int32_t top=std::max(tile.y,window.y),bottom=std::min(tileBottom,window.y+window.height);
  const auto paintBackground=[&](uint16_t *destination,int32_t x,int32_t y,size_t count) {
    if (outgoing) cachedZoomCopy<Swap>(destination,outgoing+size_t(y)*sourceStride+x,count);
    else std::fill_n(destination,count,background);
  };
  const auto paintRows=[&](int32_t first,int32_t end) {
    if (first>=end) return;
    uint16_t *destination=output+size_t(first-tile.y)*stride;
    if (!tile.x&&size_t(tile.width)==stride&&stride==sourceStride) {
      paintBackground(destination,0,first,size_t(end-first)*stride);
      return;
    }
    for (int32_t y=first;y<end;++y) paintBackground(output+size_t(y-tile.y)*stride,tile.x,y,tile.width);
  };
  if (left>=right||top>=bottom) {
    paintRows(tile.y,tileBottom);
    return;
  }
  paintRows(tile.y,top);

  const uint32_t stepX=cachedZoomStepX(viewport.width,window.width);
  const uint32_t phaseX=uint32_t(left-window.x)*stepX;
  const uint32_t divisor=uint32_t(window.height);
  const uint32_t quotientY=uint32_t(viewport.height)/divisor,remainderY=uint32_t(viewport.height)%divisor;
  const uint64_t startY=uint64_t(top-window.y)*uint32_t(viewport.height);
  const size_t row=size_t(startY/divisor)+viewport.y;
  uint32_t error=uint32_t(startY%divisor);
  const size_t sourceRowStep=size_t(quotientY)*sourceStride;
  const uint16_t *source=incoming+row*sourceStride+viewport.x;
  uint16_t *destination=output+size_t(top-tile.y)*stride;
  for (int32_t y=top;y<bottom;++y,destination+=stride) {
    if (tile.x<left) paintBackground(destination,tile.x,y,left-tile.x);
    if (right<tileRight) paintBackground(destination+(right-tile.x),right,y,tileRight-right);
    cachedZoomRow<Swap>(destination+(left-tile.x),source,phaseX,stepX,right-left);
    if (y+1==bottom) break;
    // Carry the exact remainder instead of dividing and multiplying each row.
    source+=sourceRowStep;error+=remainderY;
    if (error>=divisor) {source+=sourceStride;error-=divisor;}
  }
  paintRows(bottom,tileBottom);
}

inline void paintCachedZoom565(const Rect &viewport,const Rect &window,const DirtyRect &tile,
                               uint16_t *output,size_t stride,const uint16_t *incoming,
                               const uint16_t *outgoing,size_t sourceStride,uint16_t background,bool swapOrder) {
  if (swapOrder) paintCachedZoom565<true>(viewport,window,tile,output,stride,incoming,outgoing,sourceStride,background);
  else paintCachedZoom565<false>(viewport,window,tile,output,stride,incoming,outgoing,sourceStride,background);
}

}}}
