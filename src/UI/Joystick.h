#pragma once
#ifndef NICE_GFX_UI_JOYSTICK_H
#define NICE_GFX_UI_JOYSTICK_H
#include <cmath>
#include <stdint.h>

// Standalone input, independent of the renderer and game action types.
// Screen coordinates: +x right, +y down. See also @nice-gfx/html-ui/joystick.
namespace nice_gfx {
enum class JoystickMode : uint8_t { FixedEight, FloatingEight, FloatingFour, FixedFour };
enum JoystickDirection : uint8_t { StickLeft=1, StickRight=2, StickUp=4, StickDown=8 };
struct JoystickPoint {
  double x,y;
  constexpr JoystickPoint(double px=0,double py=0):x(px),y(py){}
};
struct JoystickRect {
  double x,y,width,height;
  constexpr JoystickRect(double px=0,double py=0,double w=0,double h=0):x(px),y(py),width(w),height(h){}
};
struct JoystickSample {
  int16_t x,y; // Signed normalized axes, -32767..32767.
  uint8_t directions;
  bool active;
  constexpr JoystickSample(int16_t ax=0,int16_t ay=0,uint8_t mask=0,bool held=false)
    :x(ax),y(ay),directions(mask),active(held){}
};

inline JoystickPoint radialAxes(double x, double y, double deadzone=.12) {
  const double length=std::hypot(x,y);
  if(!std::isfinite(length)||!std::isfinite(deadzone)||deadzone<0||deadzone>=1||length<=deadzone+1e-9)return {};
  const double magnitude=((length>1?1:length)-deadzone)/(1-deadzone);
  return {std::floor(x/length*magnitude*32767+.5)/32767,std::floor(y/length*magnitude*32767+.5)/32767};
}

// Bounds may be supplied by the host without converting its rectangle type.
// The first contact owns the stick until cancellation. A separate visual
// anchor lets the activation rectangle extend beyond the visible base.
template<class Bounds>
struct BasicJoystick {
  static constexpr double DefaultTravel=32, DefaultKnob=64;
  int pointerId=-1;
  double x=0, y=0; // Raw unit disk, for drawing without a deadzone.
  bool seen=false;
  double originX=0, originY=0;
  JoystickMode mode=JoystickMode::FixedEight;

  bool active() const { return pointerId>=0; }
  void cancel() { *this=BasicJoystick{}; }
  static bool valid(Bounds b) {
    return b.width>0 && b.height>0 && std::isfinite(b.x) && std::isfinite(b.y) &&
           std::isfinite(b.width) && std::isfinite(b.height);
  }
  static bool contains(Bounds b, double px, double py) {
    if(!valid(b))return false;
    const double dx=(px-b.x-b.width*.5)/(b.width*.5), dy=(py-b.y-b.height*.5)/(b.height*.5);
    return dx*dx+dy*dy<=1;
  }
  static bool floating(JoystickMode m) { return m==JoystickMode::FloatingEight||m==JoystickMode::FloatingFour; }

  bool move(int id, double px, double py, Bounds bounds, JoystickMode initialMode=JoystickMode::FixedEight,
            Bounds visual={}, double travelPixels=DefaultTravel) {
    if(active()&&pointerId!=id)return false;
    if(id<0||!valid(bounds)||!std::isfinite(px)||!std::isfinite(py)||!std::isfinite(travelPixels)||travelPixels<=0) {
      cancel();return false;
    }
    const bool separate=valid(visual);
    if(!active()) {
      const bool inside=px>=bounds.x&&py>=bounds.y&&px<bounds.x+bounds.width&&py<bounds.y+bounds.height;
      if(!(floating(initialMode)||separate ? inside : contains(bounds,px,py)))return false;
      pointerId=id;mode=initialMode;
      originX=px;originY=py;
    }
    seen=true;
    if(!floating(mode)) {
      const auto &anchor=separate?visual:bounds;
      originX=anchor.x+anchor.width*.5;originY=anchor.y+anchor.height*.5;
    }
    const double travel=separate||floating(mode)?travelPixels:(bounds.width<bounds.height?bounds.width:bounds.height)*.25;
    x=(px-originX)/travel;y=(py-originY)/travel;
    const double length=std::hypot(x,y);
    if(!std::isfinite(length)){cancel();return false;}
    if(length>1){x/=length;y/=length;}
    return true;
  }
  uint8_t directions(double deadzone=.20) const {
    if(!active()||!std::isfinite(deadzone)||deadzone<0||deadzone>=1||std::hypot(x,y)<=deadzone+1e-9)return 0;
    if(mode==JoystickMode::FloatingFour||mode==JoystickMode::FixedFour) {
      if(std::fabs(x)>std::fabs(y))return x>0?StickRight:StickLeft;
      return y>0?StickDown:StickUp;
    }
    static constexpr uint8_t octants[]={StickRight,StickRight|StickDown,StickDown,StickDown|StickLeft,
                                        StickLeft,StickLeft|StickUp,StickUp,StickUp|StickRight};
    return octants[(int(std::floor(std::atan2(y,x)/.78539816339744830962+.5))+8)%8];
  }
  JoystickPoint axes(double deadzone=.12) const { return active()?radialAxes(x,y,deadzone):JoystickPoint{}; }
  JoystickSample sample(double digital=.2, double analog=.12) const {
    const auto a=axes(analog);
    return {int16_t(std::round(a.x*32767)),int16_t(std::round(a.y*32767)),directions(digital),active()};
  }
};
using Joystick=BasicJoystick<JoystickRect>;
}
#endif
