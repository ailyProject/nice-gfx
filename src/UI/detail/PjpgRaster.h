#pragma once
#include "Rgb565Blend.h"

namespace nice_gfx { namespace htmlui { namespace detail {
#if defined(__GNUC__)
#define NICE_GFX_PJPG_PIXEL_INLINE inline __attribute__((always_inline))
#else
#define NICE_GFX_PJPG_PIXEL_INLINE inline
#endif
// Red and blue occupy independent 16-bit lanes. Applying the difference
// from the background costs one multiply for both channels. The largest
// lane sum is 31*255+127, so the /255 rounding cannot cross lanes.
NICE_GFX_PJPG_PIXEL_INLINE uint16_t blendPjpgPixel(uint16_t front,uint16_t back,uint8_t alpha) {
  const uint32_t frontRB=((uint32_t(front)&0xf800u)<<5)|(front&31u);
  const uint32_t backRB=((uint32_t(back)&0xf800u)<<5)|(back&31u);
  const uint32_t rb=rgb565_blend::divide255Pair((frontRB-backRB)*alpha+backRB*255u+0x007f007fu);
  const uint32_t frontG=(front>>5)&63u,backG=(back>>5)&63u;
  const uint32_t g=rgb565_blend::divide255((frontG-backG)*alpha+backG*255u+127u);
  return uint16_t(((rb>>5)&0xf800u)|(g<<5)|(rb&31u));
}
template<bool Wire>
NICE_GFX_PJPG_PIXEL_INLINE void storePjpgPixel(uint16_t &dst,uint16_t src,uint8_t alpha) {
  if(!alpha)return;
  if(alpha!=255)src=blendPjpgPixel(src,Wire?rgb565_blend::fromWire(dst):dst,alpha);
  dst=Wire?rgb565_blend::toWire(src):src;
}
// Called only after peeling to a 4-byte boundary. Byte 0 is always the
// least-significant lane so a mixed group's masks come from this one load.
NICE_GFX_PJPG_PIXEL_INLINE uint32_t pjpgAlphaWord(const uint8_t *data) {
#if defined(__GNUC__)
  data=static_cast<const uint8_t *>(__builtin_assume_aligned(data,4));
#endif
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  uint32_t word;
  memcpy(&word,data,sizeof(word));
  return word;
#else
  return uint32_t(data[0])|(uint32_t(data[1])<<8)|(uint32_t(data[2])<<16)|(uint32_t(data[3])<<24);
#endif
}
template<bool Wire>
inline void copyPjpgOpaque(uint16_t *dst,const uint16_t *src,size_t count) {
  if constexpr(!Wire)memcpy(dst,src,count*sizeof(uint16_t));
  else for(size_t x=0;x<count;++x)dst[x]=rgb565_blend::toWire(src[x]);
}
template<bool Wire>
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O3")))
#endif
inline void compositePjpgRow(uint16_t *dst,const uint16_t *src,const uint8_t *alpha,size_t width) {
  size_t x=0;
  // Clip offsets can leave any byte alignment even on an aligned A8 plane.
  while(x<width && (reinterpret_cast<uintptr_t>(alpha+x)&3u)){
    storePjpgPixel<Wire>(dst[x],src[x],alpha[x]);++x;
  }
  while(width-x>=4) {
    uint32_t mask=pjpgAlphaWord(alpha+x);
    if(mask==0||mask==UINT32_MAX) {
      const size_t start=x;
      do{x+=4;}while(width-x>=4&&pjpgAlphaWord(alpha+x)==mask);
      if(mask)copyPjpgOpaque<Wire>(dst+start,src+start,x-start);
    } else {
      for(size_t n=0;n<4;++n,++x,mask>>=8)storePjpgPixel<Wire>(dst[x],src[x],uint8_t(mask));
    }
  }
  for(;x<width;++x)storePjpgPixel<Wire>(dst[x],src[x],alpha[x]);
}

#if defined(NICE_GFX_PJPG_REDRAW_AB) && NICE_GFX_PJPG_REDRAW_AB
inline bool pjpgScaledEnabled=true;
inline uint32_t pjpgScaledRows=0;
inline void setPjpgScaledRowsEnabled(bool enabled){pjpgScaledEnabled=enabled;pjpgScaledRows=0;}
inline uint32_t pjpgScaledFastRows(){return pjpgScaledRows;}
#endif

// Share the exact mixed-alpha calculation across all four scale patterns.
// The second destination may contain a different underlying layer.
template<bool Wire>
#if defined(__GNUC__)
__attribute__((noinline))
#endif
inline void blendPjpgSample(uint16_t *dst,uint16_t color,uint8_t alpha,bool twice) {
  const uint16_t back0=dst[0];
  const uint16_t first=blendPjpgPixel(color,Wire?rgb565_blend::fromWire(back0):back0,alpha);
  dst[0]=Wire?rgb565_blend::toWire(first):first;
  if(twice){
    const uint16_t back1=dst[1];
    const uint16_t second=back0==back1?first:blendPjpgPixel(color,Wire?rgb565_blend::fromWire(back1):back1,alpha);
    dst[1]=Wire?rgb565_blend::toWire(second):second;
  }
}
template<bool Wire>
NICE_GFX_PJPG_PIXEL_INLINE void compositePjpgSample(uint16_t *dst,const uint16_t *src,uint8_t alpha,bool twice) {
  if(!alpha)return;
  const uint16_t color=*src;
  if(alpha!=255){blendPjpgSample<Wire>(dst,color,alpha,twice);return;}
  const uint16_t stored=Wire?rgb565_blend::toWire(color):color;
  dst[0]=stored;
  if(twice)dst[1]=stored;
}
template<bool Wire>
#if defined(__GNUC__)
__attribute__((noinline))
#endif
inline void compositePjpgScaleEdge(uint16_t *dst,const uint16_t *src,const uint8_t *mask,
                                   unsigned first,unsigned end,unsigned group) {
  for(unsigned x=first;x<end;++x,++dst){
    const unsigned lane=x*4/group;
    compositePjpgSample<Wire>(dst,src+lane,mask[lane],false);
  }
}

// For a scale of 5/4, 6/4, 7/4 or 8/4, every four source samples have
// the same expansion pattern. Clipped ends still use the complete box's phase.
template<unsigned Group,bool Wire>
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O3")))
#endif
inline void compositePjpgScaleGroups(uint16_t *dst,const uint16_t *colors,const uint8_t *alpha,
                                     uint32_t first,uint32_t end) {
  const uint32_t group=first/Group;
  const unsigned offset=first%Group;
  const uint16_t *src=colors+group*4;
  const uint8_t *mask=alpha+group*4;
  unsigned remaining=end-first;
  if(offset){
    const unsigned lead=remaining<Group-offset?remaining:Group-offset;
    compositePjpgScaleEdge<Wire>(dst,src,mask,offset,offset+lead,Group);
    remaining-=lead;
    if(!remaining)return;
    dst+=lead;src+=4;mask+=4;
  }
  while(remaining>=Group){
    // Valid decoder callbacks may provide an unaligned A8 row.
    uint32_t coverage;
    memcpy(&coverage,mask,sizeof(coverage));
    if(coverage){
      constexpr unsigned p1=(Group+3)/4,p2=(Group*2+3)/4,p3=(Group*3+3)/4;
      compositePjpgSample<Wire>(dst,src,mask[0],p1==2);
      compositePjpgSample<Wire>(dst+p1,src+1,mask[1],p2-p1==2);
      compositePjpgSample<Wire>(dst+p2,src+2,mask[2],p3-p2==2);
      compositePjpgSample<Wire>(dst+p3,src+3,mask[3],Group-p3==2);
    }
    dst+=Group;remaining-=Group;
    if(remaining){src+=4;mask+=4;}
  }
  if(remaining)compositePjpgScaleEdge<Wire>(dst,src,mask,0,remaining,Group);
}

inline unsigned pjpgScaleGroup(uint16_t sourceWidth,int32_t targetWidth){
  if(targetWidth<=sourceWidth||targetWidth>2*int32_t(sourceWidth))return 0;
  const unsigned width4=4u*unsigned(targetWidth);
  return width4%sourceWidth?0:width4/sourceWidth;
}
template<bool Wire>
inline void compositePjpgUpscaledRow(uint16_t *dst,const uint16_t *src,const uint8_t *alpha,
                                     unsigned group,uint32_t first,uint32_t end) {
  switch(group){
    case 5:compositePjpgScaleGroups<5,Wire>(dst,src,alpha,first,end);break;
    case 6:compositePjpgScaleGroups<6,Wire>(dst,src,alpha,first,end);break;
    case 7:compositePjpgScaleGroups<7,Wire>(dst,src,alpha,first,end);break;
    case 8:compositePjpgScaleGroups<8,Wire>(dst,src,alpha,first,end);break;
    default:return;
  }
#if defined(NICE_GFX_PJPG_REDRAW_AB) && NICE_GFX_PJPG_REDRAW_AB
  ++pjpgScaledRows;
#endif
}
#undef NICE_GFX_PJPG_PIXEL_INLINE
}}}
