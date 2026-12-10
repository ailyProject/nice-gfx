#pragma once
#include "../../Core/Status.h"
#include "../../Display/Viewport.h"

namespace nice_gfx {
// Controller supplies its own readFrame semantics. Only coordinate mapping
// and clipping are shared between touch controllers.
template<class Controller,class Viewport>
class ViewportTouch : public Controller {
 public:
  using Controller::Controller;
  using Frame=typename Controller::Frame;
  using MapPoint=ViewportPoint(*)(int,int);
  static constexpr int Width=Viewport::Width, Height=Viewport::Height;

  bool getTouchFrame(Frame &out,uint16_t width,uint16_t height) {
    out={};
    if (width!=Width || height!=Height || !mapPoint_) {
      this->status_=Status::InvalidArgument;
      return false;
    }
    Frame raw{};
    this->readFrame(raw);
    if (Controller::status()!=Status::Ok) return false;
    out.ready=raw.ready;
    for (size_t i=0;i<raw.count;++i) {
      const auto &contact=raw.contacts[i];
      if (!Viewport::contains(contact.x,contact.y)) continue;
      const auto p=mapPoint_(contact.x,contact.y);
      if (p.x<0 || p.x>=Width || p.y<0 || p.y>=Height) continue;
      out.contacts[out.count++]={uint16_t(p.x),uint16_t(p.y),contact.pressure,contact.id};
    }
    return out.count!=0;
  }
 protected:
  MapPoint mapPoint_=Viewport::toLogical;
};
} // namespace nice_gfx
