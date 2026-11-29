#pragma once
#include "../Display/OrientationPolicy.h"
#include "Input.h"

namespace nice_gfx { namespace htmlui {

// Single UI-task transaction. Hooks supply select(direction), commits(), scans()
// and dim(0..255). Interrupt callbacks only advance the board's scan counter.
template<class Hooks> class AdaptiveOrientation {
 public:
  orientation::Policy policy;
  void begin(int base, bool automatic, bool fade) {
    base_ = base;
    fade_ = fade;
    policy.init(3, base, automatic);
  }

  // In both directions ignore old single/multi-touch tails until a clean release.
  bool allowTouch(TouchSample sample, uint32_t now) {
    if (!blocked_) return true;
    if (phase_ != Idle || sample != TouchSample::Released) releasing_ = false;
    else if (!releasing_) { releasing_ = true; releasedAt_ = now; }
    else if (now - releasedAt_ >= 30) blocked_ = false;
    return false;
  }
  bool allowsKeys() const { return phase_ == Idle; }

  Status poll(View &view, TouchInput &touch, const LayoutVariantDesc &alternate, uint32_t now) {
    using namespace orientation;
    policy.tick(now);
    if (phase_ == Idle) {
      const int request = policy.read(Request);
      if (request < 0 || view.refreshing() || view.transitioning()) return Status::Ok;
      if (!policy.claim(request)) return Status::Ok;
      target_ = request;
      phaseAt_ = now;
      phase_ = Dim;
      blocked_ = true;
      releasing_ = false;
      touch.cancel(view);
    }
    if (phase_ == Dim) {
      const uint32_t t = now - phaseAt_;
      if (fade_ && !dim(t < 48 ? 255 - t * 95 / 48 : 160)) fade_ = false;
      if (fade_ && t < 48) return Status::Ok;
      if (t >= 2000) { finish(false, now); return Status::Ok; }
      if (view.refreshing() || view.transitioning()) return Status::Ok;
      const auto *layout = target_ == base_ ? nullptr : &alternate;
      Status result = view.prepareLayout(layout);
      if (result == Status::Busy) return Status::Ok;
      if (result == Status::Ok) result = Hooks::select(target_);
      if (result == Status::Busy) return Status::Ok;
      if (result != Status::Ok) { finish(false, now); return Status::Ok; }
      commits_ = Hooks::commits();
      result = view.applyLayout(layout);
      if (result != Status::Ok) { startRestore(now); return Status::Ok; }
      phase_ = Drawing;
      phaseAt_ = now;
    }
    if (phase_ == Restore && !view.refreshing()) {
      const int old = policy.read(Current);
      const auto *layout = old == base_ ? nullptr : &alternate;
      Status result = view.prepareLayout(layout);
      if (result == Status::Ok) result = Hooks::select(old);
      if (result == Status::Ok) result = view.applyLayout(layout);
      if (result == Status::Busy && now - phaseAt_ < 2000) return Status::Ok;
      if (result != Status::Ok) return hardFailure(result, now);
      commits_ = Hooks::commits();
      phase_ = RestoreDrawing;
    }
    if ((phase_ == Drawing || phase_ == RestoreDrawing) && Hooks::commits() != commits_) {
      scan_ = Hooks::scans();
      phase_ = phase_ == Drawing ? Scan : RestoreScan;
    }
    if ((phase_ == Scan || phase_ == RestoreScan) && uint32_t(Hooks::scans() - scan_) >= 2) {
      policy.ack(target_, phase_ == Scan, now);
      phaseAt_ = now;
      phase_ = fade_ ? Brighten : Idle;
    }
    if (now - phaseAt_ >= 2000) {
      if (phase_ == Drawing || phase_ == Scan) startRestore(now);
      else if (phase_ == Restore || phase_ == RestoreDrawing || phase_ == RestoreScan)
        return hardFailure(Status::IoError, now);
    }
    if (phase_ == Brighten) {
      const uint32_t t = now - phaseAt_;
      dim(t < 80 ? 160 + t * 95 / 80 : 255);
      if (t >= 80) phase_ = Idle;
    }
    return Status::Ok;
  }
  Status transferFailed(View &, const LayoutVariantDesc &, uint32_t now, Status error) {
    if (phase_ == Failed) return error;
    if (phase_ == Drawing || phase_ == Scan) { startRestore(now); return Status::Ok; }
    if (phase_ == Restore || phase_ == RestoreDrawing || phase_ == RestoreScan) return hardFailure(error, now);
    if (phase_ != Idle) finish(false, now);
    return error;
  }
 private:
  enum Phase { Idle, Dim, Drawing, Scan, Brighten, Restore, RestoreDrawing, RestoreScan, Failed } phase_ = Idle;
  int base_ = 0, target_ = 0, lastDim_ = 255;
  bool fade_ = false, blocked_ = false, releasing_ = false;
  uint32_t phaseAt_ = 0, releasedAt_ = 0, commits_ = 0, scan_ = 0;
  bool dim(int level) {
    if (level == lastDim_) return true;
    if (!Hooks::dim(uint8_t(level))) return false;
    lastDim_ = level;
    return true;
  }
  void finish(bool success, uint32_t now) {
    dim(255);
    policy.ack(target_, success, now);
    phase_ = Idle;
  }
  void startRestore(uint32_t now) { phase_ = Restore; phaseAt_ = now; }
  Status hardFailure(Status result, uint32_t now) {
    finish(false, now);
    phase_ = Failed;
    return result;
  }
};
} }
