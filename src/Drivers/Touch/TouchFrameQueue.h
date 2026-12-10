#pragma once
#include "../../Core/Status.h"
#include <stddef.h>

namespace nice_gfx {
// One producer and one consumer; the owner serializes calls. Frames are in
// logical coordinates. Never coalesce tracking-ID changes or release edges.
template<class FrameType, unsigned Width, unsigned Height, size_t Slots=64>
class TouchFrameQueue {
 public:
  using Frame=FrameType;
  static constexpr size_t Capacity=Slots;
  static_assert(Slots > 0 && Width > 0 && Height > 0, "empty touch queue or canvas");
  struct Sample { Frame frame; Status status=Status::Ok; uint32_t sampledAt=0; bool motion=false; };
  bool publish(Frame frame, Status status, uint32_t at) {
    if (!valid(frame)) { frame={}; status=Status::IoError; }
    if (lost_) {
      if (status!=Status::Ok || frame.count) return false;
      lost_=false; previous_={}; previousStatus_=Status::IoError;
    }
    const bool edge=status!=previousStatus_ || ids(frame)!=ids(previous_);
    if (!edge && samePositions(frame,previous_)) return false;
    previous_=frame; previousStatus_=status;
    if (count_==Capacity) {
      ++overflows_;
      discardPendingGesture();
      samples_[0]={{},Status::IoError,at,false};
      count_=1;
      return false;
    }
    samples_[(head_+count_)%Capacity]={frame,status,at,!edge};
    if (++count_>peak_) peak_=count_;
    return true;
  }
  bool pop(Sample &out) {
    if (!count_) return false;
    out=samples_[head_]; head_=(head_+1)%Capacity; --count_;
    return true;
  }
  bool popLatestMotion(Sample &out) {
    if (!pop(out)) return false;
    if (out.motion) while (count_ && samples_[head_].motion) pop(out);
    return true;
  }
  void discardPendingGesture() { head_=count_=0; lost_=true; }
  void reset() {
    head_=count_=peak_=overflows_=0;
    lost_=false; previous_={}; previousStatus_=Status::Ok;
  }
  size_t depth() const {return count_;}
  size_t peak() const {return peak_;}
  uint32_t overflows() const {return overflows_;}
 private:
  static bool valid(const Frame &f) {
    if (f.count>sizeof(f.contacts)/sizeof(f.contacts[0])) return false;
    uint16_t seen=0;
    for (size_t i=0;i<f.count;++i) {
      const auto &p=f.contacts[i];
      if (p.id>=16 || p.x>=Width || p.y>=Height || (seen & (1u<<p.id))) return false;
      seen|=uint16_t(1u<<p.id);
    }
    return true;
  }
  static uint16_t ids(const Frame &f) {
    uint16_t mask=0;
    for (size_t i=0;i<f.count;++i) mask|=uint16_t(1u<<f.contacts[i].id);
    return mask;
  }
  static bool samePositions(const Frame &a,const Frame &b) {
    if (a.count!=b.count) return false;
    for (size_t i=0;i<a.count;++i) {
      const auto &p=a.contacts[i];
      size_t j=0;
      for (;j<b.count;++j) {
        const auto &q=b.contacts[j];
        if (p.id==q.id && p.x==q.x && p.y==q.y) break;
      }
      if (j==b.count) return false;
    }
    return true;
  }
  Sample samples_[Slots];
  Frame previous_{};
  Status previousStatus_=Status::Ok;
  size_t head_=0,count_=0,peak_=0;
  uint32_t overflows_=0;
  bool lost_=false;
};
} // namespace nice_gfx
