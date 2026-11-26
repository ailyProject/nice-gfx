#pragma once

#include "../../Core/BuildConfig.h"
#include "RotatedRgb565Composition.h"
#include "RotatedRgb565Deck.h"
#include "RotatedRgb565Slide.h"
#include "SystemModalRowWorker.h"
#include <algorithm>

#ifndef NICE_GFX_S31_CACHED_FRAME_WORKER
#define NICE_GFX_S31_CACHED_FRAME_WORKER 0
#endif

#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
#include <esp_cache.h>
#endif

namespace nice_gfx { namespace platform { namespace detail {

struct PhysicalRowDamage {
  DirtyRect damage[16];
  size_t count = 0, pixels = 0;
  int32_t firstRow = 0, lastRow = 0;

  void add(DirtyRect area) {
    const auto end = area.x + area.width;
    firstRow = count ? std::min(firstRow, area.x) : area.x;
    lastRow = std::max(lastRow, end);
    damage[count++] = area;
    pixels += area.pixels();
  }
};

// The caller has validated the damage rectangles against the retained sources.
// Logical X is the physical row axis. Split on a complete cache-line row
// boundary so neither writer can invalidate or flush the other's cache lines.
inline bool splitPhysicalRowDamage(const uint16_t *target, size_t stride, const DirtyRect *damage, size_t count,
                                   PhysicalRowDamage &owner, PhysicalRowDamage &worker) {
  if (!target || !stride || stride % 32 || (reinterpret_cast<uintptr_t>(target) & 63u) ||
      !damage || !count || count > 16) return false;
  int32_t first = damage[0].x, last = first;
  for (size_t index = 0; index < count; ++index) {
    const auto &area = damage[index];
    first = std::min(first, area.x);
    last = std::max(last, area.x + area.width);
  }
  const auto split = first + (last - first) / 2;
  for (size_t index = 0; index < count; ++index) {
    const auto &area = damage[index];
    const auto end = area.x + area.width;
    if (area.x < split) owner.add({area.x, area.y, std::min(split, end) - area.x, area.height});
    if (end > split) {
      const auto left = std::max(area.x, split);
      worker.add({left, area.y, end - left, area.height});
    }
  }
  return owner.pixels >= 65536 && worker.pixels >= 65536 && owner.lastRow <= worker.firstRow;
}

template<class Synchronize>
inline Status drawCachedZoomRows(uint16_t *target, const uint16_t *source, size_t stride,
                                 DirtyRect viewport, DirtyRect window, const PhysicalRowDamage &rows,
                                 uint16_t *columns, Synchronize sync, const uint16_t *backdrop = nullptr) {
  composeRotatedZoomRgb565(target, source, stride, viewport, window, rows.damage, rows.count, columns, backdrop);
  return sync(target + size_t(rows.firstRow) * stride, size_t(rows.lastRow - rows.firstRow) * stride * sizeof(uint16_t));
}

#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
inline Status syncPhysicalRowDamage(uint16_t *output, size_t bytes) {
  return esp_cache_msync(output, bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M) == ESP_OK ? Status::Ok : Status::IoError;
}

template<class Draw>
inline Status tryDrawPhysicalRows(uint16_t *target, size_t stride, const DirtyRect *damage, size_t count, const Draw &draw) {
  PhysicalRowDamage ownerRows, workerRows;
  if (!splitPhysicalRowDamage(target, stride, damage, count, ownerRows, workerRows)) return Status::Unsupported;
  struct Work {
    const Draw &draw;
    const PhysicalRowDamage &rows;
    Status result = Status::IoError;

    static void run(void *context) noexcept {
      auto &work = *static_cast<Work *>(context);
      work.result = work.draw(work.rows, true);
    }
  } work{draw, workerRows};
  auto ticket = system_modal_row_worker::tryBegin(Work::run, &work);
  if (!ticket) return Status::Unsupported;
  const auto result = draw(ownerRows, false);
  ticket.join();
  return result == Status::Ok ? work.result : result;
}
#endif

template<size_t PhysicalWidth>
inline Status tryComposeCachedZoomParallel(uint16_t *target, const uint16_t *source, DirtyRect viewport, DirtyRect window,
                                           const DirtyRect *damage, size_t count, uint16_t *ownerColumns,
                                           const uint16_t *backdrop = nullptr) {
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
  // A separate column table must fit on the shared worker's fixed stack.
  if (PhysicalWidth > 1024) return Status::Unsupported;
  return tryDrawPhysicalRows(target, PhysicalWidth, damage, count, [&](const PhysicalRowDamage &rows, bool worker) {
    if (worker) {
      uint16_t columns[PhysicalWidth];
      return drawCachedZoomRows(target, source, PhysicalWidth, viewport, window, rows, columns, syncPhysicalRowDamage, backdrop);
    }
    return drawCachedZoomRows(target, source, PhysicalWidth, viewport, window, rows, ownerColumns, syncPhysicalRowDamage, backdrop);
  });
#else
  (void)target; (void)source; (void)viewport; (void)window;
  (void)damage; (void)count; (void)ownerColumns; (void)backdrop;
  return Status::Unsupported;
#endif
}

inline Status tryComposeCachedSlideParallel(uint16_t *target, size_t stride, const uint16_t *const *sources,
                                            const CachedSlideSlice *slices, size_t sliceCount,
                                            const DirtyRect *damage, size_t count) {
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
  return tryDrawPhysicalRows(target, stride, damage, count, [&](const PhysicalRowDamage &rows, bool) {
    composeRotatedSlide565(target, stride, sources, slices, sliceCount, rows.damage, rows.count);
    return syncPhysicalRowDamage(target + size_t(rows.firstRow) * stride,
                                 size_t(rows.lastRow - rows.firstRow) * stride * sizeof(uint16_t));
  });
#else
  (void)target; (void)stride; (void)sources; (void)slices; (void)sliceCount; (void)damage; (void)count;
  return Status::Unsupported;
#endif
}

template<size_t PhysicalWidth>
inline Status tryComposeCachedDeckParallel(uint16_t *target, const CachedDeckComposition &composition,
                                           const DirtyRect *damage, size_t count, uint16_t *ownerColumns) {
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
  if constexpr (PhysicalWidth > 1024) return Status::Unsupported;
  else return tryDrawPhysicalRows(target, PhysicalWidth, damage, count, [&](const PhysicalRowDamage &rows, bool worker) {
    if (worker) {
      uint16_t columns[PhysicalWidth];
      composeRotatedDeck565(target, PhysicalWidth, composition, rows.damage, rows.count, columns);
    } else composeRotatedDeck565(target, PhysicalWidth, composition, rows.damage, rows.count, ownerColumns);
    return syncPhysicalRowDamage(target + size_t(rows.firstRow) * PhysicalWidth,
                                 size_t(rows.lastRow - rows.firstRow) * PhysicalWidth * sizeof(uint16_t));
  });
#else
  (void)target; (void)composition; (void)damage; (void)count; (void)ownerColumns;
  return Status::Unsupported;
#endif
}

}}} // namespace nice_gfx::platform::detail
