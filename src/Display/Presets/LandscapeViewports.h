#pragma once
#include <cstddef>
#include <cstdint>

#include "../Viewport.h"

// Legacy landscape layouts. New applications select their own DisplayViewport.
namespace nice_gfx {
namespace jc4880 {
using View = DisplayViewport<800,480,480,800,true>;
using Point = ViewportPoint;
constexpr int Width=View::Width, Height=View::Height, PhysicalWidth=480, PhysicalHeight=800;
constexpr Point toPhysical(int x,int y){return View::toPhysical(x,y);}
constexpr Point toGame(int x,int y){return View::toLogical(x,y);}
inline void rotateRows(const uint16_t *src,size_t stride,int first,int rows,uint16_t *out){View::renderRows(src,stride,first,rows,out);}
}
namespace jc1060 {
using View = DisplayViewport<800,480,1024,600,false,12,0,1000,600>;
using Point = ViewportPoint;
constexpr int Width=View::Width, Height=View::Height, PhysicalWidth=1024, PhysicalHeight=600;
constexpr int ViewportX=12, ViewportWidth=1000;
constexpr bool containsPhysical(int x,int y){return View::contains(x,y);}
constexpr Point toPhysical(int x,int y){return View::toPhysical(x,y);}
constexpr Point toGame(int x,int y){return View::toLogical(x,y);}
inline void scaleRows(const uint16_t *src,size_t stride,int first,int rows,uint16_t *out){View::renderRows(src,stride,first,rows,out);}
}
} // namespace nice_gfx
