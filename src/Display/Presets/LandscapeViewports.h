#pragma once
#include <cstddef>
#include <cstdint>

namespace nice_gfx {
namespace jc4880 {
constexpr int Width=800, Height=480, PhysicalWidth=480, PhysicalHeight=800;
struct Point { int x,y; };
constexpr Point toPhysical(int x,int y){return {Height-1-y,x};}
constexpr Point toGame(int x,int y){return {y,Height-1-x};}
// Native-endian RGB565. One physical scanline reads one logical column.
inline void rotateRows(const uint16_t *source,size_t stride,int firstRow,int rows,uint16_t *out){
  for(int y=0;y<rows;++y)for(int x=0;x<PhysicalWidth;++x)
    out[size_t(y)*PhysicalWidth+x]=source[size_t(Height-1-x)*stride+firstRow+y];
}
} // namespace jc4880
namespace jc1060 {
constexpr int Width=800,Height=480,PhysicalWidth=1024,PhysicalHeight=600;
constexpr int ViewportX=12,ViewportWidth=1000;
struct Point { int x,y; };
constexpr bool containsPhysical(int x,int y){return x>=ViewportX&&x<ViewportX+ViewportWidth&&y>=0&&y<PhysicalHeight;}
constexpr Point toGame(int x,int y){return {(x-ViewportX)*4/5,y*4/5};}
// Select the first physical sample that represents this logical pixel.
constexpr Point toPhysical(int x,int y){return {ViewportX+(x*5+3)/4,(y*5+3)/4};}
// Uniform 5/4 nearest-neighbor scaling, with twelve black columns on each side.
inline void scaleRows(const uint16_t *source,size_t stride,int firstRow,int rows,uint16_t *out){
  for(int y=0;y<rows;++y)for(int x=0;x<PhysicalWidth;++x)
    out[size_t(y)*PhysicalWidth+x]=containsPhysical(x,firstRow+y)?
      source[size_t((firstRow+y)*4/5)*stride+(x-ViewportX)*4/5]:0;
}
} // namespace jc1060
} // namespace nice_gfx
