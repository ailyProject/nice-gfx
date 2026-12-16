#pragma once
#include "Compiled.h"
#include "CornerRadius.h"
#include "MotionGeometry.h"
#include <algorithm>
#include <math.h>

namespace nice_gfx { namespace htmlui {

inline bool validShape(const NodeDesc &node) {
  if(node.kind!=Kind::Shape)return node.shape==nullptr;
  const ShapeDesc *s=node.shape;
  if(!s||uint8_t(s->type)>uint8_t(ShapeType::Polygon)||s->flags>7||s->strokeWidth>devicePixels(64)||
     !s->viewWidth||s->viewWidth>4096||!s->viewHeight||s->viewHeight>4096||s->count>64)return false;
  if ((s->flags & ShapeSmooth) && s->type != ShapeType::Circle && s->type != ShapeType::Ellipse) return false;
  if((s->flags&ShapeStroke)&&!s->strokeWidth)return false;
  if((s->type==ShapeType::Line||s->type==ShapeType::Polyline)&&(s->flags&ShapeFill))return false;
  const bool vertices=s->type==ShapeType::Line||s->type==ShapeType::Polyline||s->type==ShapeType::Polygon;
  if(!vertices)return !s->count&&!s->points;
  if(!s->points||(s->type==ShapeType::Line?s->count!=2:s->count<(s->type==ShapeType::Polygon?3:2)))return false;
  for(uint8_t i=0;i<s->count;++i)if(s->points[i].x>s->viewWidth||s->points[i].y>s->viewHeight)return false;
  return true;
}

namespace shape_raster {
struct Point { float x,y; };
constexpr float PixelEpsilon=1e-4f;
inline Rect intersection(Rect a,Rect b) {
  const int32_t left=std::max(a.x,b.x),top=std::max(a.y,b.y);
  const int32_t right=int32_t(std::min(int64_t(a.x)+a.width,int64_t(b.x)+b.width));
  const int32_t bottom=int32_t(std::min(int64_t(a.y)+a.height,int64_t(b.y)+b.height));
  return {left,top,std::max<int32_t>(0,right-left),std::max<int32_t>(0,bottom-top)};
}
// All scan conversions sample the integer pixel center in original node
// coordinates. Cropping only bounds the loops; it never changes geometry.
template<class Canvas> struct Raster {
  Canvas &canvas;Rect clip;
  void span(int32_t y,float first,float last,uint16_t color) {
    if(first>last||y<clip.y||y>=clip.y+clip.height)return;
    const int32_t left=int32_t(ceilf(std::max(first,float(clip.x))-PixelEpsilon));
    const int32_t right=int32_t(floorf(std::min(last,float(clip.x+clip.width-1))+PixelEpsilon));
    if(left<=right)canvas.fillRect(left,y,right-left+1,1,color);
  }
  bool rows(float top,float bottom,int32_t &first,int32_t &last) const {
    if(top>bottom||bottom<clip.y||top>clip.y+clip.height-1)return false;
    first=int32_t(ceilf(std::max(top,float(clip.y))-PixelEpsilon));
    last=int32_t(floorf(std::min(bottom,float(clip.y+clip.height-1))+PixelEpsilon));
    return first<=last;
  }
  static bool ellipseSpan(float cx,float cy,float rx,float ry,int32_t y,float &left,float &right) {
    if(rx<0||ry<0)return false;
    const float dy=y-cy;
    if(fabsf(dy)>ry)return false;
    const float extent=ry>0?rx*sqrtf(std::max(0.0f,1.0f-dy*dy/(ry*ry))):rx;
    left=cx-extent;right=cx+extent;return true;
  }
  void ellipse(float cx,float cy,float rx,float ry,float stroke,const ShapeDesc &shape) {
    const bool outline=(shape.flags&ShapeStroke)&&stroke>0,fill=(shape.flags&ShapeFill)!=0;
    if(!outline&&!fill)return;
    const float outside=outline?stroke:0;
    int32_t first,last;if(!rows(cy-ry-outside,cy+ry+outside,first,last))return;
    for(int32_t y=first;y<=last;++y) {
      float left,right;
      if(!outline) { if(ellipseSpan(cx,cy,rx,ry,y,left,right))span(y,left,right,shape.fillColor);continue; }
      if(!ellipseSpan(cx,cy,rx+stroke,ry+stroke,y,left,right))continue;
      float innerLeft,innerRight;
      if(!ellipseSpan(cx,cy,rx-stroke,ry-stroke,y,innerLeft,innerRight))span(y,left,right,shape.strokeColor);
      else {
        // The inner boundary belongs to the interior. Integer limits make
        // the two outline spans disjoint without reading background pixels.
        span(y,left,ceilf(innerLeft-PixelEpsilon)-1,shape.strokeColor);
        if(fill)span(y,innerLeft,innerRight,shape.fillColor);
        span(y,floorf(innerRight+PixelEpsilon)+1,right,shape.strokeColor);
      }
    }
  }
  void rectangle(float left,float top,float right,float bottom,float stroke,const ShapeDesc &shape) {
    const bool outline=(shape.flags&ShapeStroke)&&stroke>0,fill=(shape.flags&ShapeFill)!=0;
    if(!outline&&!fill)return;
    const float outside=outline?stroke:0;
    int32_t first,last;if(!rows(top-outside,bottom+outside,first,last))return;
    for(int32_t y=first;y<=last;++y) {
      if(!outline){span(y,left,right,shape.fillColor);continue;}
      if(y<top+stroke||y>bottom-stroke||left+stroke>right-stroke)span(y,left-stroke,right+stroke,shape.strokeColor);
      else {
        span(y,left-stroke,ceilf(left+stroke-PixelEpsilon)-1,shape.strokeColor);
        if(fill)span(y,left+stroke,right-stroke,shape.fillColor);
        span(y,floorf(right-stroke+PixelEpsilon)+1,right+stroke,shape.strokeColor);
      }
    }
  }
  static bool roundedRectangleSpan(float left,float top,float right,float bottom,const float *radii,int32_t y,float &first,float &last) {
    if(left>right||top>bottom||y<top||y>bottom)return false;

    const float limit=std::min((right-left)*0.5f,(bottom-top)*0.5f);
    const auto inset=[&](unsigned topCorner,unsigned bottomCorner){
      const float upper=std::min(radii[topCorner],limit),lower=std::min(radii[bottomCorner],limit);
      const float radius=y<top+upper?upper:y>bottom-lower?lower:0;
      const float dy=y<top+upper?top+upper-y:y>bottom-lower?y-(bottom-lower):0;

      return radius>0?radius-sqrtf(std::max(0.0f,radius*radius-dy*dy)):0;
    };

    first=left+inset(0,3);last=right-inset(1,2);return true;
  }

  void roundedRectangle(float left,float top,float right,float bottom,const float *radii,const ShapeDesc &shape) {
    const bool outline=(shape.flags&ShapeStroke)&&shape.strokeWidth>0,fill=(shape.flags&ShapeFill)!=0;

    if(!outline&&!fill)return;

    const float stroke=outline?shape.strokeWidth:0;
    float innerRadii[4];

    for(unsigned corner=0;corner<4;++corner)innerRadii[corner]=std::max(0.0f,radii[corner]-stroke);

    int32_t first,last;if(!rows(top,bottom,first,last))return;

    for(int32_t y=first;y<=last;++y){
      float leftEdge,rightEdge;

      if(!roundedRectangleSpan(left,top,right,bottom,radii,y,leftEdge,rightEdge))continue;
      if(!outline){span(y,leftEdge,rightEdge,shape.fillColor);continue;}

      float innerLeft,innerRight;

      if(!roundedRectangleSpan(left+stroke,top+stroke,right-stroke,bottom-stroke,innerRadii,y,innerLeft,innerRight))span(y,leftEdge,rightEdge,shape.strokeColor);
      else {
        span(y,leftEdge,ceilf(innerLeft-PixelEpsilon)-1,shape.strokeColor);
        if(fill)span(y,innerLeft,innerRight,shape.fillColor);
        span(y,floorf(innerRight+PixelEpsilon)+1,rightEdge,shape.strokeColor);
      }
    }
  }

  static int crossings(const Point *p,int count,float y,float *crossing) {
    int used=0;
    for(int i=0,j=count-1;i<count;j=i++) {
      const Point &a=p[j],&b=p[i];
      // Count shared vertices once, including on self-intersecting paths.
      if((a.y<=y&&b.y>y)||(b.y<=y&&a.y>y))crossing[used++]=a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y);
    }
    std::sort(crossing,crossing+used);
    return used;
  }

  void polygon(const Point *p,int count,uint16_t color) {
    float top=p[0].y,bottom=top;
    for(int i=1;i<count;++i){top=std::min(top,p[i].y);bottom=std::max(bottom,p[i].y);}
    int32_t first,last;if(!rows(top,bottom,first,last))return;
    float crossing[64];
    for(int32_t y=first;y<=last;++y) {
      const int used=crossings(p,count,float(y),crossing);
      for(int i=0;i+1<used;i+=2)span(y,crossing[i],ceilf(crossing[i+1]-PixelEpsilon)-1,color);
    }
  }
  void capsule(Point a,Point b,float radius,uint16_t color) {
    if(std::max(a.x,b.x)+radius<clip.x||std::min(a.x,b.x)-radius>clip.x+clip.width-1)return;
    int32_t first,last;if(!rows(std::min(a.y,b.y)-radius,std::max(a.y,b.y)+radius,first,last))return;
    const float dx=b.x-a.x,dy=b.y-a.y,length=sqrtf(dx*dx+dy*dy);
    if(!length) {
      for(int32_t y=first;y<=last;++y){float left,right;if(ellipseSpan(a.x,a.y,radius,radius,y,left,right))span(y,left,right,color);}return;
    }
    const float nx=-dy*radius/length,ny=dx*radius/length;
    const Point corners[4]={{a.x+nx,a.y+ny},{b.x+nx,b.y+ny},{b.x-nx,b.y-ny},{a.x-nx,a.y-ny}};
    for(int32_t y=first;y<=last;++y) {
      float left=0,right=0;bool found=false;
      const auto include=[&](float x){if(!found){left=right=x;found=true;}else{left=std::min(left,x);right=std::max(right,x);}};
      for(int i=0,j=3;i<4;j=i++) {
        const Point &c=corners[j],&d=corners[i];
        if(c.y==d.y){if(y==c.y){include(c.x);include(d.x);}}
        else if(y>=std::min(c.y,d.y)&&y<=std::max(c.y,d.y))include(c.x+(y-c.y)*(d.x-c.x)/(d.y-c.y));
      }
      for(const Point &end:{a,b}){float l,r;if(ellipseSpan(end.x,end.y,radius,radius,y,l,r)){include(l);include(r);}}
      if(found)span(y,left,right,color);
    }
  }
};
inline void mapPoints(const ShapeDesc &shape, Point *points, float left, float top, float width, float height) {
  for (int i=0; i<shape.count; ++i) {
    points[i]={left+float(shape.points[i].x)*width/shape.viewWidth,
               top+float(shape.points[i].y)*height/shape.viewHeight};
  }
}
} // namespace shape_raster

// Visible rows only, fixed-size vertex/crossing storage, no heap or framebuffer.
// The caller supplies the actual tile/ancestor intersection rather than the
// canvas datum getters, which intentionally retain full-screen coordinates.
template<class Canvas> void renderShape(Canvas &canvas,const ShapeDesc &shape,Rect box,Rect clipped,uint8_t radius=0,const uint8_t *corners=nullptr) {
  clipped=shape_raster::intersection(box,clipped);if(clipped.width<=0||clipped.height<=0)return;
  shape_raster::Raster<Canvas> raster{canvas,clipped};
  const float stroke=(shape.flags&ShapeStroke)?shape.strokeWidth*0.5f:0;
  const float insetX=std::min(stroke,(box.width-1)*0.5f),insetY=std::min(stroke,(box.height-1)*0.5f);
  const float left=box.x+insetX,top=box.y+insetY,width=std::max(0.0f,box.width-1-2*insetX),height=std::max(0.0f,box.height-1-2*insetY);
  if(shape.type==ShapeType::Circle||shape.type==ShapeType::Ellipse) {
    const float rx=(shape.type==ShapeType::Circle?std::min(width,height):width)*0.5f;
    const float ry=shape.type==ShapeType::Circle?rx:height*0.5f;
    raster.ellipse(box.x+(box.width-1)*0.5f,box.y+(box.height-1)*0.5f,rx,ry,stroke,shape);return;
  }
  if(shape.type==ShapeType::Rect){
    float radii[4];float outerRadius=0;

    for(unsigned corner=0;corner<4;++corner){
      radii[corner]=std::min(float(corners?corners[corner]:radius),std::min((box.width-1)*0.5f,(box.height-1)*0.5f));
      outerRadius=std::max(outerRadius,radii[corner]);
    }
    // Keep radius-zero raster coverage unchanged. Rounded geometry is defined
    // on the outer box, so its full-width stroke never protrudes past corners.
    if(outerRadius>0)raster.roundedRectangle(box.x,box.y,box.x+box.width-1,box.y+box.height-1,radii,shape);
    else raster.rectangle(left,top,left+width,top+height,stroke,shape);
    return;
  }
  shape_raster::Point points[64];
  shape_raster::mapPoints(shape,points,left,top,width,height);
  if(shape.type==ShapeType::Polygon&&(shape.flags&ShapeFill))raster.polygon(points,shape.count,shape.fillColor);
  if(stroke<=0)return;
  for(int i=1;i<shape.count;++i)raster.capsule(points[i-1],points[i],stroke,shape.strokeColor);
  if(shape.type==ShapeType::Polygon)raster.capsule(points[shape.count-1],points[0],stroke,shape.strokeColor);
}

namespace shape_raster {
// Prepare vertices once per node, then rasterize only the destination rows in
// the current display tile. Curves use a bounded 64-sided contour; authored
// polygons retain their original vertices. No bitmap or heap storage is used.
struct TransformedShape {
  Point points[64];uint8_t count=0;bool closed=false;
  float stroke=0;const ShapeDesc &shape;
  TransformedShape(const ShapeDesc &source,Rect content,Rect pivot,uint16_t scale,int16_t rotation,uint8_t radius=0,int16_t pivotX=50,int16_t pivotY=50,const uint8_t *corners=nullptr):shape(source) {
    if(content.width<=0||content.height<=0||!scale)return;
    const float originalStroke=(shape.flags&ShapeStroke)?shape.strokeWidth*0.5f:0;
    const float insetX=std::min(originalStroke,(content.width-1)*0.5f),insetY=std::min(originalStroke,(content.height-1)*0.5f);
    const float left=content.x+insetX,top=content.y+insetY;
    const float width=std::max(0.0f,content.width-1-2*insetX),height=std::max(0.0f,content.height-1-2*insetY);
    closed=shape.type!=ShapeType::Line&&shape.type!=ShapeType::Polyline;
    if(shape.type==ShapeType::Line||shape.type==ShapeType::Polyline||shape.type==ShapeType::Polygon) {
      count=shape.count;
      for(uint8_t i=0;i<count;++i)points[i]={left+float(shape.points[i].x)*width/shape.viewWidth,top+float(shape.points[i].y)*height/shape.viewHeight};
    }else if(shape.type==ShapeType::Rect&&!radius&&!corners) {
      count=4;points[0]={left,top};points[1]={left+width,top};points[2]={left+width,top+height};points[3]={left,top+height};
    }else {
      count=64;
      const bool rounded=shape.type==ShapeType::Rect;
      const float rx=(shape.type==ShapeType::Circle?std::min(width,height):width)*0.5f;
      const float ry=shape.type==ShapeType::Circle?rx:height*0.5f;
      float radii[4];

      for(unsigned corner=0;corner<4;++corner)
        radii[corner]=std::max(0.0f,std::min(float(corners?corners[corner]:radius),std::min((content.width-1)*0.5f,(content.height-1)*0.5f))-originalStroke);
      // A recurrence avoids per-vertex/device trigonometry. One revolution is
      // 64 segments; every sixteenth point starts the next rounded corner.
      float cosine=1,sine=0;
      constexpr float stepCos=0.9951847267f,stepSin=0.0980171403f;
      for(uint8_t i=0;i<count;++i) {
        if(rounded){const uint8_t quadrant=i/16;const unsigned cornerIndex[]={2,3,0,1};const float corner=radii[cornerIndex[quadrant]];const float cx=(quadrant==0||quadrant==3)?left+width-corner:left+corner;
          const float cy=quadrant<2?top+height-corner:top+corner;points[i]={cx+cosine*corner,cy+sine*corner};}
        else points[i]={content.x+(content.width-1)*0.5f+cosine*rx,content.y+(content.height-1)*0.5f+sine*ry};
        const float next=cosine*stepCos-sine*stepSin;sine=sine*stepCos+cosine*stepSin;cosine=next;
      }
    }
    // Match MotionGeometry's quantized inverse exactly. Geometry coordinates
    // name integer pixel centers, hence the half-pixel shift from box edges.
    const motion_geometry::Inverse inverse(scale,rotation);
    const float c=float(inverse.xx)/65536.0f,s=float(inverse.xy)/65536.0f,denominator=c*c+s*s;
    const float cx=pivot.x+(pivotX==50?(pivot.width-1)*0.5f:float(pivot.width-1)*pivotX/100.0f),cy=pivot.y+(pivotY==50?(pivot.height-1)*0.5f:float(pivot.height-1)*pivotY/100.0f);
    for(uint8_t i=0;i<count;++i){const float x=points[i].x-cx,y=points[i].y-cy;points[i]={cx+(c*x-s*y)/denominator,cy+(s*x+c*y)/denominator};}
    stroke=originalStroke/sqrtf(denominator);
  }
  template<class Canvas> void paint(Canvas &canvas,Rect clipped) const {
    if(!count||clipped.width<=0||clipped.height<=0)return;
    Raster<Canvas> raster{canvas,clipped};
    if(closed&&(shape.flags&ShapeFill))raster.polygon(points,count,shape.fillColor);
    if(stroke<=0)return;
    for(uint8_t i=1;i<count;++i)raster.capsule(points[i-1],points[i],stroke,shape.strokeColor);
    if(closed)raster.capsule(points[count-1],points[0],stroke,shape.strokeColor);
  }
};
} // namespace shape_raster

template<class Canvas> void renderTransformedShape(Canvas &canvas,const ShapeDesc &shape,Rect box,Rect clipped,uint16_t scale,int16_t rotation,uint8_t radius=0,int16_t pivotX=50,int16_t pivotY=50) {
  if(scale==1024&&rotation%360==0){renderShape(canvas,shape,box,clipped,radius);return;}
  shape_raster::TransformedShape(shape,box,box,scale,rotation,radius,pivotX,pivotY).paint(canvas,clipped);
}

}} // namespace nice_gfx::htmlui
