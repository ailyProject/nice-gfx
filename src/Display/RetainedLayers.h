#pragma once
#if __has_include("DirtyRegions.h")
#include "DirtyRegions.h"
#else
#include "Refresh.h"
#endif
#include <algorithm>

namespace nice_gfx { namespace retained_layers {
using nice_gfx::DirtyRect;
using nice_gfx::Status;

inline bool contains(const DirtyRect& a, const DirtyRect& b) {
  return a.x <= b.x && a.y <= b.y && b.x + b.width <= a.x + a.width &&
         b.y + b.height <= a.y + a.height;
}
inline DirtyRect intersection(const DirtyRect& a, const DirtyRect& b) {
  const int x = std::max(a.x, b.x), y = std::max(a.y, b.y);
  return {x, y, std::min(a.x + a.width, b.x + b.width) - x,
                std::min(a.y + a.height, b.y + b.height) - y};
}

// All overlay rectangles sample the same opaque full-size overlay. When a
// field write crosses a HUD edge only its intersection needs restoring.
// Coalesce within a single overlay's bounds so gaps between panels stay field pixels.
template<unsigned Width, unsigned Height, class PaintField, class PaintOverlay>
Status paint(const DirtyRect* areas, size_t areaCount, const DirtyRect* field, size_t fieldCount,
             const DirtyRect* ui, size_t uiCount, bool sameUi, bool uiDelta,
             PaintField paintField, PaintOverlay paintOverlay) {
  nice_gfx::DirtyRegions<32> background;
  for (size_t i = 0; i < fieldCount; ++i) {
    bool hidden = false;
    for (size_t j = 0; j < areaCount && !hidden; ++j) hidden = contains(areas[j], field[i]);
    if (!hidden) background.add(field[i], Width, Height);
  }
  for (size_t i = 0; i < background.size(); ++i) {
    const auto status = paintField(background[i]);
    if (status != Status::Ok) return status;
  }
  for (size_t j = 0; j < areaCount; ++j) {
    nice_gfx::DirtyRegions<8> patches;
    if (sameUi || uiDelta) {
      if (!sameUi) for (size_t i = 0; i < uiCount; ++i)
        patches.add(intersection(areas[j], ui[i]), Width, Height);
      for (size_t i = 0; i < background.size(); ++i)
        patches.add(intersection(areas[j], background[i]), Width, Height);
    } else patches.add(areas[j], Width, Height);
    // Each PPA submission has fixed setup and cache costs. For fragmented
    // damage bound that overhead to the previous single-blit cost per panel.
    if (patches.size() > 1) {
      const auto status = paintOverlay(areas[j]);
      if (status != Status::Ok) return status;
    } else if (!patches.empty()) {
      const auto status = paintOverlay(patches[0]);
      if (status != Status::Ok) return status;
    }
  }
  return Status::Ok;
}
// Missing logical damage for each inactive portrait buffer. A buffer may miss
// multiple commits while queued or displayed. Never read or write those slots;
// accumulate the union until the slot is acquired again.
template<unsigned Width, unsigned Height, size_t SlotCount>
class LogicalScanoutDamage {
  using Regions = nice_gfx::DirtyRegions<16>;
  bool known_[SlotCount]{};
  Regions missing_[SlotCount];
  Regions edits_;
public:
  void forget(size_t slot) { known_[slot] = false; missing_[slot].clear(); }
  void reset() { for (size_t i=0; i<SlotCount; ++i) forget(i); edits_.clear(); }
  void damage(const DirtyRect& rect) { edits_.add(rect, Width, Height); }
  void cancel() { edits_.clear(); }
  template<class Rotate>
  Status paint(size_t slot, Rotate rotate) const {
    if (!known_[slot]) return rotate(DirtyRect{0,0,Width,Height});
    Regions needed = missing_[slot];
    for (size_t i=0; i<edits_.size(); ++i) needed.add(edits_[i], Width, Height);
    for (size_t i=0; i<needed.size(); ++i) {
      const auto status = rotate(needed[i]);
      if (status != Status::Ok) return status;
    }
    return Status::Ok;
  }
  // Advance the logical baseline only after a successful SDK submission.
  void committed(size_t slot) {
    for (size_t i=0; i<SlotCount; ++i) {
      if (i == slot || !known_[i]) continue;
      for (size_t j=0; j<edits_.size(); ++j) missing_[i].add(edits_[j], Width, Height);
    }
    known_[slot] = true;
    missing_[slot].clear();
    edits_.clear();
  }
};


}} // namespace nice_gfx::retained_layers
