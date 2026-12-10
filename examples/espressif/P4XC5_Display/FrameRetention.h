#pragma once
#include <NICE_GFX.h>

inline bool verifyFrameRetention(NICE_GFX &gfx) {
  using namespace nice_gfx;
  Backend *panel = detail::DisplayAccess::panel(gfx);
  if (!panel || gfx.width() < 96 || gfx.height() < 8) return false;

  gfx.fillScreen(GFX_BLACK);
  // Distinct implicit frames exercise both SDK buffers and their neighbors.
  gfx.fillRect(1, 1, 3, 3, GFX_RED);
  gfx.fillRect(13, 1, 3, 3, GFX_GREEN);
  gfx.fillRect(25, 1, 3, 3, GFX_BLUE);
  if (gfx.lastError() != Status::Ok) return false;
  NativeFramebuffer map;
  if (panel->mapNativeFramebuffer(map) != Status::Ok) return false;
  auto row = map.pixels + map.stride;
  const bool colors = row[0] == GFX_BLACK && row[1] == GFX_RED &&
                      row[12] == GFX_BLACK && row[13] == GFX_GREEN &&
                      row[24] == GFX_BLACK && row[25] == GFX_BLUE;
  // The implicit map must preserve this store, which bypasses drawing.
  row[40] = GFX_YELLOW;
  if (panel->finish() != Status::Ok) return false;
  gfx.fillRect(41, 1, 1, 1, GFX_MAGENTA);
  // Seventeen disjoint rectangles exceed the bounded damage journal.
  gfx.startWrite();
  for (int i = 0; i < 17; ++i) gfx.fillRect(1 + 5*i, 5, 1, 1, GFX_CYAN);
  gfx.endWrite();
  if (gfx.lastError() != Status::Ok || panel->mapNativeFramebuffer(map) != Status::Ok) return false;
  row = map.pixels + map.stride;
  bool preserved = row[1] == GFX_RED && row[13] == GFX_GREEN && row[25] == GFX_BLUE &&
                   row[40] == GFX_YELLOW && row[41] == GFX_MAGENTA && row[42] == GFX_BLACK;
  row = map.pixels + 5 * map.stride;
  for (int i = 0; i < 17; ++i)
    preserved = preserved && row[1 + 5*i] == GFX_CYAN && row[2 + 5*i] == GFX_BLACK;
  return panel->finish() == Status::Ok && colors && preserved;
}
