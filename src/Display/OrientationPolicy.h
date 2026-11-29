#pragma once
// Feed board-calibrated estimates of DOWN in milligravity
// (screen axes right/down/inwards). Call all methods on the same UI task.
// Each operation uses the same unsigned monotonic clock in milliseconds.
#include <stdint.h>

namespace nice_gfx { namespace orientation {

enum Reason {
  Ready, Settling, Stable, Flat, Invalid, Stale, Unsupported, Suggested,
  PendingDisplay, Locked, Applied, DisplayFailed, Expired, Boundary
};

enum Field { Current, Automatic, Candidate, Suggestion, Request, Outcome, StableDirection, InFlight };

class Policy {
public:
  void init(int allowedMask, int displayedOrientation, bool automatic) {
    mask_ = allowedMask & 15;
    current_ = displayedOrientation >= 0 && displayedOrientation < 4 ? displayedOrientation : 0;
    inFlight_ = -1;
    auto_ = automatic;
    resetObservation();
    reason_ = auto_ ? Ready : Locked;
  }

  void mode(bool automatic, uint32_t now) {
    tick(now);
    if (auto_ == automatic) return;
    auto_ = automatic;
    resetObservation();
    if (!auto_) queueLockRestore();
    reason_ = request_ >= 0 ? PendingDisplay : (auto_ ? Ready : Locked);
  }

  void manual(int target, uint32_t now) {
    // A manual choice starts a new lock even while automatic rotation is on.
    mode(false, now);
    resetObservation();
    if (!allowed(target)) { queueLockRestore(); reason_ = Unsupported; return; }
    if (target == anticipated()) { reason_ = inFlight_ >= 0 ? PendingDisplay : Locked; return; }
    request_ = target;
    explicitRequest_ = true;
    reason_ = PendingDisplay;
  }

  void feed(uint32_t now, int x, int y, int z, bool valid) {
    tick(now);
    if (seenSample_ && now - lastSample_ > 100 && candidate_ >= 0) candidate_ = -1;
    seenSample_ = true;
    lastSample_ = now;
    if (explicitRequest_) return;

    // Bound before squaring so malformed sensor integers cannot overflow.
    if (!valid || !bounded(x) || !bounded(y) || !bounded(z)) {
      losePose(Invalid); return;
    }
    const int magnitude2 = x*x + y*y + z*z;
    if (magnitude2 < 750*750 || magnitude2 > 1250*1250) { losePose(Invalid); return; }
    if (absolute(z) >= 850) { losePose(Flat); return; }

    const int ax = absolute(x), ay = absolute(y);
    const bool alongX = ax > ay;
    const int major = alongX ? ax : ay;
    const int minor = alongX ? ay : ax;
    const int proposal = alongX ? (x < 0 ? 1 : 3) : (y >= 0 ? 0 : 2);
    const bool holding = proposal == candidate_ || proposal == stable_;
    if (major < (holding ? 600 : 700) || major - minor < (holding ? 80 : 200)) {
      losePose(Boundary); return;
    }
    if (!allowed(proposal)) { losePose(Unsupported); return; }
    if (stable_ == proposal) return;
    if (candidate_ != proposal) {
      losePose(Settling);
      candidate_ = proposal;
      candidateSince_ = now;
      return;
    }
    if (now - candidateSince_ < 250) return;

    stable_ = proposal;
    candidate_ = -1;
    // A different confirmed pose rearms a timed-out/failed suggestion. Flat,
    // noise or a communications gap alone must not repeatedly prompt the user.
    if (lastHandled_ == proposal) {
      reason_ = lastOutcome_; return;
    }
    lastHandled_ = proposal;
    if (proposal == anticipated()) { remember(inFlight_ >= 0 ? PendingDisplay : Stable); return; }
    if (auto_) {
      request_ = proposal;
      remember(PendingDisplay);
    } else {
      suggestion_ = proposal;
      suggestionSince_ = now;
      remember(Suggested);
    }
  }

  void tick(uint32_t now) {
    if (seenSample_ && now-lastSample_ >= 250) {
      seenSample_ = false;
      losePose(Stale);
    }
    if (suggestion_ >= 0 && now-suggestionSince_ >= 5000) {
      suggestion_ = -1;
      remember(Expired);
    }
  }

  // Optional adapter for boards which already output a fused quaternion.
  // q=(w,x,y,z) rotates installed screen-body coordinates into world ENU;
  // world DOWN is (0,0,-1). Projecting through R(q)^T removes yaw.
  void feedQuaternion(uint32_t now, float w, float x, float y, float z, bool valid) {
    const float norm2 = w*w + x*x + y*y + z*z;
    // Reject non-finite, near-zero and grossly unnormalized inputs before
    // integer conversion. Small normalization errors are corrected by norm2.
    if (!valid || !(norm2 >= 0.81f && norm2 <= 1.21f)) {
      feed(now,0,0,0,false);
      return;
    }
    const float scale = 1000.0f / norm2;
    const int gx = nearestMg(2.0f * (w*y - x*z) * scale);
    const int gy = nearestMg(-2.0f * (y*z + w*x) * scale);
    const int gz = nearestMg((x*x + y*y - z*z - w*w) * scale);
    feed(now,gx,gy,gz,true);
  }

  void accept(uint32_t now) {
    tick(now);
    if (auto_ || suggestion_ < 0) return;
    request_ = suggestion_;
    suggestion_ = -1;
    explicitRequest_ = true;
    remember(PendingDisplay);
  }

  // Claim immediately before giving the frame to the display driver. A newer
  // sensor sample or preference can replace the queue, never a claimed frame.
  bool claim(int target) {
    if (target < 0 || inFlight_ >= 0 || request_ != target) return false;
    inFlight_ = target;
    request_ = -1;
    explicitRequest_ = false;
    reason_ = PendingDisplay;
    return true;
  }

  // A driver must acknowledge exactly once per claim after the frame outcome
  // is known. The one-in-flight contract keeps completions serialized.
  void ack(int target, bool success, uint32_t now) {
    tick(now);
    if (inFlight_ < 0 || target != inFlight_) return;
    inFlight_ = -1;
    if (success) current_ = target;
    // A failed frame leaves the last displayed orientation untouched. A queued
    // return to that orientation is thus already satisfied.
    if (request_ == current_) {
      request_ = -1;
      explicitRequest_ = false;
    }
    if (suggestion_ == current_) suggestion_ = -1;
    if (request_ >= 0) { reason_ = PendingDisplay; return; }
    if (suggestion_ >= 0) { reason_ = Suggested; return; }
    if (lastHandled_ < 0 || lastHandled_ == target) {
      lastHandled_ = target;
      remember(success ? Applied : DisplayFailed);
    } else {
      reason_ = success ? Applied : DisplayFailed;
    }
  }

  int read(int key) const {
    switch (key) {
      case 0: return current_;
      case 1: return auto_ ? 1 : 0;
      case 2: return candidate_;
      case 3: return suggestion_;
      case 4: return request_;
      case 5: return reason_;
      case 6: return stable_;
      case 7: return inFlight_;
      default: return -1;
    }
  }

private:
  int mask_, current_, candidate_, stable_, suggestion_, request_, lastHandled_, inFlight_;
  Reason reason_, lastOutcome_;
  uint32_t lastSample_, candidateSince_, suggestionSince_;
  bool auto_, seenSample_, explicitRequest_;

  static bool bounded(int value) { return value >= -1250 && value <= 1250; }
  static int nearestMg(float value) { return static_cast<int>(value < 0 ? value - 0.5f : value + 0.5f); }
  static int absolute(int value) { return value < 0 ? -value : value; }
  bool allowed(int direction) const {
    return direction >= 0 && direction < 4 && (mask_ & (1 << direction)) != 0;
  }
  int anticipated() const { return inFlight_ >= 0 ? inFlight_ : current_; }
  void queueLockRestore() {
    if (inFlight_ >= 0 && inFlight_ != current_ && allowed(current_)) {
      request_ = current_;
      explicitRequest_ = true;
    }
  }
  void remember(Reason outcome) { reason_ = lastOutcome_ = outcome; }
  void resetObservation() {
    candidate_ = stable_ = suggestion_ = request_ = lastHandled_ = -1;
    seenSample_ = explicitRequest_ = false;
    lastOutcome_ = Ready;
    lastSample_ = candidateSince_ = suggestionSince_ = 0;
  }
  void losePose(Reason why) {
    candidate_ = stable_ = -1;
    if (suggestion_ >= 0) { suggestion_ = -1; lastHandled_ = -1; }
    if (explicitRequest_) return;
    if (request_ >= 0) {
      request_ = -1;
      lastHandled_ = -1;  // An uncommitted auto-request may be proposed again.
    }
    reason_ = why;
  }
};
} } // namespace nice_gfx::orientation
