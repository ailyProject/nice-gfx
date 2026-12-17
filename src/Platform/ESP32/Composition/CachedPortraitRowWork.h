#pragma once

#include "../../../Core/BuildConfig.h"
#include "RotatedRgb565Composition.h"
#include "RotatedRgb565Deck.h"
#include "RotatedRgb565Pager.h"
#include "RotatedRgb565Slide.h"
#include "../Workers/SystemModalRowWorker.h"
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
                                    PhysicalRowDamage &owner, PhysicalRowDamage &worker,
                                    size_t minPixelsPerPart = 65536) {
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
  return owner.pixels >= minPixelsPerPart && worker.pixels >= minPixelsPerPart && owner.lastRow <= worker.firstRow;
}

template<class Synchronize>
inline Status drawCachedZoomRows(uint16_t *target, const uint16_t *source, size_t sourceStride,
                                 DirtyRect viewport, DirtyRect window, const PhysicalRowDamage &rows,
                                 uint16_t *columns, Synchronize sync, const uint16_t *backdrop = nullptr,
                                 size_t targetStride = 0, bool deferWriteback = false) {
  if (!targetStride) targetStride = sourceStride;
  composeRotatedZoomRgb565(target, source, sourceStride, viewport, window, rows.damage, rows.count,
                           columns, backdrop, targetStride);
  if (deferWriteback) return Status::Ok;
  return sync(target + size_t(rows.firstRow) * targetStride,
              size_t(rows.lastRow - rows.firstRow) * targetStride * sizeof(uint16_t));
}

#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
inline Status syncPhysicalRowDamage(uint16_t *output, size_t bytes) {
  return esp_cache_msync(output, bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M) == ESP_OK ? Status::Ok : Status::IoError;
}

template<class Draw>
inline Status tryDrawPhysicalRows(uint16_t *target, size_t stride, const DirtyRect *damage, size_t count,
                                  const Draw &draw, size_t minPixelsPerPart = 65536) {
  PhysicalRowDamage ownerRows, workerRows;
  if (!splitPhysicalRowDamage(target, stride, damage, count, ownerRows, workerRows, minPixelsPerPart))
    return Status::Unsupported;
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

#if defined(CONFIG_IDF_TARGET_ESP32P4)
constexpr size_t kCachedTransitionMinPartPixels = 32768;
constexpr size_t kCachedZoomMinPartPixels = 16384;
#else
constexpr size_t kCachedTransitionMinPartPixels = 65536;
constexpr size_t kCachedZoomMinPartPixels = kCachedTransitionMinPartPixels;
#endif

template<size_t PhysicalWidth>
inline Status tryComposeCachedZoomParallel(uint16_t *target, const uint16_t *source, DirtyRect viewport, DirtyRect window,
                                           const DirtyRect *damage, size_t count, uint16_t *ownerColumns,
                                           const uint16_t *backdrop = nullptr, size_t targetStride = PhysicalWidth,
                                           bool deferOwnerWriteback = false) {
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
  // A separate column table must fit on the shared worker's fixed stack.
  if constexpr (PhysicalWidth > 1024) return Status::Unsupported;
  else return tryDrawPhysicalRows(target, targetStride, damage, count, [&](const PhysicalRowDamage &rows, bool worker) {
    if (worker) {
      uint16_t columns[PhysicalWidth];
      return drawCachedZoomRows(target, source, PhysicalWidth, viewport, window, rows, columns,
                               syncPhysicalRowDamage, backdrop, targetStride);
    }
    return drawCachedZoomRows(target, source, PhysicalWidth, viewport, window, rows, ownerColumns,
                             syncPhysicalRowDamage, backdrop, targetStride, deferOwnerWriteback);
  }, kCachedZoomMinPartPixels);
#else
  (void)target; (void)source; (void)viewport; (void)window;
  (void)damage; (void)count; (void)ownerColumns; (void)backdrop; (void)targetStride; (void)deferOwnerWriteback;
  return Status::Unsupported;
#endif
}

inline Status tryComposeCachedSlideParallel(uint16_t *target, size_t sourceStride, const uint16_t *const *sources,
                                            const CachedSlideSlice *slices, size_t sliceCount,
                                            const DirtyRect *damage, size_t count, size_t targetStride,
                                            bool deferOwnerWriteback = false) {
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
  return tryDrawPhysicalRows(target, targetStride, damage, count, [&](const PhysicalRowDamage &rows, bool worker) {
    composeRotatedSlide565(target, sourceStride, sources, slices, sliceCount, rows.damage, rows.count, targetStride);
    if (!worker && deferOwnerWriteback) return Status::Ok;
    return syncPhysicalRowDamage(target + size_t(rows.firstRow) * targetStride,
                                 size_t(rows.lastRow - rows.firstRow) * targetStride * sizeof(uint16_t));
  }, kCachedTransitionMinPartPixels);
#else
  (void)target; (void)sourceStride; (void)sources; (void)slices; (void)sliceCount;
  (void)damage; (void)count; (void)targetStride; (void)deferOwnerWriteback;
  return Status::Unsupported;
#endif
}

template<size_t PhysicalWidth>
inline Status tryComposeCachedDeckParallel(uint16_t *target, const CachedDeckComposition &composition,
                                           const DirtyRect *damage, size_t count, uint16_t *ownerColumns,
                                           size_t targetStride = PhysicalWidth, bool deferOwnerWriteback = false) {
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
  if constexpr (PhysicalWidth > 1024) return Status::Unsupported;
  else return tryDrawPhysicalRows(target, targetStride, damage, count, [&](const PhysicalRowDamage &rows, bool worker) {
    if (worker) {
      uint16_t columns[PhysicalWidth];
      composeRotatedDeck565(target, PhysicalWidth, composition, rows.damage, rows.count, columns, targetStride);
    } else composeRotatedDeck565(target, PhysicalWidth, composition, rows.damage, rows.count, ownerColumns, targetStride);
    if (!worker && deferOwnerWriteback) return Status::Ok;
    return syncPhysicalRowDamage(target + size_t(rows.firstRow) * targetStride,
                                 size_t(rows.lastRow - rows.firstRow) * targetStride * sizeof(uint16_t));
  }, kCachedTransitionMinPartPixels);
#else
  (void)target; (void)composition; (void)damage; (void)count; (void)ownerColumns; (void)targetStride;
  (void)deferOwnerWriteback;
  return Status::Unsupported;
#endif
}

inline Status tryComposeCachedPagerParallel(uint16_t *target, size_t targetWidth,
                                            const uint16_t *const *panes, size_t paneStride,
                                            const DirtyRect &band, int32_t scrollX, const DirtyRect *damage,
                                            size_t count, size_t targetStride, bool deferOwnerWriteback = false) {
#if NICE_GFX_S31_CACHED_FRAME_WORKER && NICE_GFX_DETAIL_SYSTEM_MODAL_ROW_WORKER
  return tryDrawPhysicalRows(target, targetStride, damage, count, [&](const PhysicalRowDamage &rows, bool worker) {
    composeRotatedPagerRgb565(target, targetWidth, panes, paneStride, band, scrollX, rows.damage, rows.count, targetStride);
    if (!worker && deferOwnerWriteback) return Status::Ok;
    return syncPhysicalRowDamage(target + size_t(rows.firstRow) * targetStride,
                                 size_t(rows.lastRow - rows.firstRow) * targetStride * sizeof(uint16_t));
  }, kCachedTransitionMinPartPixels);
#else
  (void)target; (void)targetWidth; (void)panes; (void)paneStride; (void)band; (void)scrollX;
  (void)damage; (void)count; (void)targetStride; (void)deferOwnerWriteback;
  return Status::Unsupported;
#endif
}

}}} // namespace nice_gfx::platform::detail
